/*
 * psnes_name.c - the SNES graphics' city name page (psnes_name.h; docs/snes-graphics-record.md 23).
 *
 * The page is the setup's NAME template (the edition's leader name page: the same name box and letter grid) with
 * the city name page's top row: the city's name from column 4 and the year at columns 20..26, as the cartridge
 * draws it for a new city and for Rename (the viewer's dumps).  The core's dialog is followed from PromptCityName's
 * entry (the city and its name) through its window (template 137) and its EDIT 103 (the text and the caret, read
 * at each of the EDIT's changes); a character reaches the EDIT as the core's own WM_CHAR, the buttons as clicks on
 * the core's OK and Cancel.  Nothing of the core is written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "pamiga_core.h"
#include "profile.h"
#include "psnes_name.h"
#include "psnes_names.h"
#include "psnes_play.h"
#include "psnes_profile.h"
#include "w16_obs.h"

#define FONT_D2 0x120000u               /* the in-game font D2:0000 (2 bits a pixel, 8 x 16) */
#define FONT_END (FONT_D2 + 0x0A00u)    /* its glyphs 00h..4Fh */
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))
#define EXPIRES_US 5000000u             /* a queued button given up */
#define GRID_X 32
#define GRID_Y 96                       /* the page's row of the grid's top (BG2 row 12) */
#define SEQ_END 0x100u                  /* a step of the kept name's typing: the End key (else a WM_CHAR) */
#define SEQ_MAX 72

/* the letter grid's characters (the cartridge's table C2:4574 in the font's codes, row by row; 41h, the middle
 * dot, typed as a space: the core's names' word separator, which the grid has no cell for) */
static const char k_grid[PSNES_NAME_ROWS][PSNES_NAME_COLS + 1] = {
    "ABCDEFGHIJKL", "MNOPQRSTUVWX", "YZabcdefghij", "klmnopqrstuv", "wxyz. \":&!?", "0123456789"};

/* ---- the page ----------------------------------------------------------------------------------------------- */
static uint16_t *bg1_map(PsnesPpu *p)
{
    return p->vram + (((unsigned)p->bgsc[0] & 0xFCu) << 8 & 0x7C00u);
}

static uint32_t bg1_chars(const PsnesPpu *p)
{
    return ((uint32_t)p->bgnba[0] & 0x0Fu) << 12 & 0x7000u;
}

/* BG1's tiles `tile` and `tile` + 10h drawn with the font's glyph `code`, its colours 0..3 as they are (the
 * edition copies them so: its stroke 1, its shadow 2, 0 transparent) */
static void glyph(PsnesPpu *p, const uint8_t *rom, unsigned tile, unsigned code)
{
    unsigned half, y, top = (code / 16u) * 32u + code % 16u;
    for (half = 0; half < 2u; half++) {
        const uint8_t *src = rom + FONT_D2 + (top + half * 16u) * 16u;
        uint16_t *dst = p->vram + ((bg1_chars(p) + (tile + half * 0x10u) * 16u) & 0x7FF0u);
        for (y = 0; y < 8u; y++) {
            dst[y] = (uint16_t)(src[y * 2u] | src[y * 2u + 1u] << 8);
            dst[8u + y] = 0;
        }
    }
}

void psnes_name_text(PsnesPpu *p, const uint8_t *rom, uint32_t size, const char *edit, int caret, const char *head,
                     int caret_on)
{
    int len, hl, first, i;
    if (p == NULL || rom == NULL || size < FONT_END || edit == NULL || head == NULL) return;
    len = (int)strlen(edit);
    hl = (int)strlen(head);
    if (caret > len) caret = len;
    if (caret < 0) caret = 0;
    first = caret > 9 ? caret - 9 : 0;
    for (i = 0; i < 10; i++)
        glyph(p, rom, 0x100u + (unsigned)i, first + i < len ? psnes_font_code((uint8_t)edit[first + i]) : 0u);
    for (i = 0; i < 10; i++) glyph(p, rom, 0x120u + (unsigned)i, i < hl ? psnes_font_code((uint8_t)head[i]) : 0u);
    for (i = 5; i < 7; i++) {
        p->oam[i * 4] = (uint8_t)(88 + 8 * (caret - first));
        if (!caret_on) p->oam[i * 4 + 1] = 0xF0u;
    }
    p->oam[513] = (uint8_t)(p->oam[513] & 0xEBu);   /* objects 5 and 6: X bit 8 clear */
}

void psnes_name_compose(PsnesPpu *p, const uint8_t *rom, uint32_t size, const PsnesNameModel *m, int caret_on)
{
    uint16_t *map;
    unsigned attr = 0x0400u, tile;
    int c, i, len, x, y;
    char digits[16];
    if (p == NULL || m == NULL) return;
    map = bg1_map(p);
    /* the template's heading (tiles 120h..129h over 130h..139h, centred) moved to column 4 */
    for (c = 31; c >= 0; c--) {
        tile = map[2 * 32 + c] & 0x3FFu;
        if (tile >= 0x120u && tile < 0x12Au) {
            attr = map[2 * 32 + c] & 0xFC00u;
            map[2 * 32 + c] = 0;
            map[3 * 32 + c] = 0;
        }
    }
    for (i = 0; i < 10; i++) {
        map[2 * 32 + 4 + i] = (uint16_t)((0x120u + (unsigned)i) | attr);
        map[3 * 32 + 4 + i] = (uint16_t)((0x130u + (unsigned)i) | attr);
    }
    /* the year to column 23, the era at row 3 (BC 02Ah 02Bh; AD 03Ah 03Bh, the status sheet's order) */
    len = snprintf(digits, sizeof digits, "%d", (m->year < 0 ? -m->year : m->year) % 100000);
    for (i = 0; i < len; i++) {
        unsigned d = (unsigned)(digits[i] - '0');
        c = 23 - (len - 1 - i);
        map[2 * 32 + c] = E(0x020u + d, 2);
        map[3 * 32 + c] = E(0x030u + d, 2);
    }
    map[3 * 32 + 25] = E(m->year < 0 ? 0x02Au : 0x03Au, 2);
    map[3 * 32 + 26] = E(m->year < 0 ? 0x02Bu : 0x03Bu, 2);
    psnes_name_text(p, rom, size, m->edit, m->caret, m->heading, caret_on && m->focus);
    /* the quill hidden (the pointer is the game's), the bracket's four corners at the cell */
    p->oam[1] = 0xF0u;
    c = m->cell >= 0 && m->cell < PSNES_NAME_COLS * PSNES_NAME_ROWS ? m->cell : PSNES_NAME_KEEP_CELL;
    x = GRID_X + 16 * (c % PSNES_NAME_COLS);
    y = GRID_Y + 16 * (c / PSNES_NAME_COLS) - 1;
    for (i = 0; i < 4; i++) {
        p->oam[(1 + i) * 4] = (uint8_t)(x + 8 * (i & 1));
        p->oam[(1 + i) * 4 + 1] = (uint8_t)(y + 8 * (i >> 1));
    }
    p->oam[512] = (uint8_t)(p->oam[512] & 0xABu);   /* objects 1..3: X bit 8 clear */
    p->oam[513] = (uint8_t)(p->oam[513] & 0xFEu);   /* object 4 */
}

int psnes_name_cell(int x, int y)
{
    int row = y + 1 - GRID_Y;           /* the frame's line y: the page's row y + 1 */
    if (x < GRID_X || x >= GRID_X + 16 * PSNES_NAME_COLS || row < 0 || row >= 16 * PSNES_NAME_ROWS) return -1;
    return row / 16 * PSNES_NAME_COLS + (x - GRID_X) / 16;
}

int psnes_name_proposal(int len, int anchor, int caret)
{
    return len > 0 && (anchor < caret ? anchor : caret) <= 0 && (anchor > caret ? anchor : caret) >= len;
}

int psnes_name_key(int cell)
{
    int r = cell / PSNES_NAME_COLS, c = cell % PSNES_NAME_COLS;
    if (cell < 0 || cell >= PSNES_NAME_COLS * PSNES_NAME_ROWS) return 0;
    if (r == 4 && c == 11) return PSNES_NAME_BACK;
    if (r == 5 && c == 10) return PSNES_NAME_KEEP;
    if (r == 5 && c == 11) return PSNES_NAME_ENTER;
    return (unsigned char)k_grid[r][c];
}

/* ---- the bridge ---------------------------------------------------------------------------------------------- */
static struct {
    int depth, owner, edit_ready, pending;
    uint16_t window, edit;
    uint32_t generation;
    uint64_t expires;
    char raw[32];                       /* the city's name as the core holds it (its own bytes) */
    uint16_t seq[SEQ_MAX];              /* the kept name typed back before OK: End, backspaces, its characters */
    int seq_n, seq_i;
    PsnesNameModel m;
} g;

void psnes_name_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
    g.m.cell = PSNES_NAME_KEEP_CELL;
}

const PsnesNameModel *psnes_name_model(void)
{
    return &g.m;
}

uint32_t psnes_name_generation(void)
{
    return g.generation;
}

uint16_t psnes_name_edit(void)
{
    return g.m.kind != PSNES_NAME_NONE ? g.edit : 0u;
}

#if CIV_OBSERVER
static uint16_t control(unsigned id)
{
    uint16_t h;
    int n = 0;
    for (h = w16q_wnd_first(g.window); h != 0u && n++ < 128; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}

static void read_edit(void)
{
    W16qEdit e;
    uint8_t prefix[256];
    if (g.edit == 0u || !w16q_edit(g.edit, &e)) return;
    /* only the shown text and the caret fold; the core's bytes stay its own.  The name the core proposes (its
     * text wholly selected) shows as the edition's empty box: a character replaces it, OK keeps it. */
    if (psnes_name_proposal(e.len, e.anchor, e.caret)) {
        g.m.edit[0] = '\0';
        g.m.caret = 0;
    } else {
        (void)pdos_fold((const uint8_t *)e.text, e.len, (uint8_t *)g.m.edit, sizeof g.m.edit);
        g.m.caret = (int)pdos_fold((const uint8_t *)e.text, e.caret < e.len ? e.caret : e.len, prefix,
                                   sizeof prefix);
    }
    g.m.focus = e.focus != 0u;
    g.generation++;
}

/* the city's name and the year at the prompt's entry */
static void read_city(int city)
{
    uint8_t rec[28], raw[33];
    int ok = 1;
    g.m.heading[0] = '\0';
    g.m.year = core_word(PA_g_gameYear, &ok);
    if (city < 0 || city > 127 || w16q_read((vptr_t)(PA_g_cities + 28u * (unsigned)city), rec, 28) != 28) return;
    raw[32] = 0;
    if (w16q_read((vptr_t)(PA_g_cityNames + 32u * rec[22]), raw, 32) != 32) return;
    raw[31] = 0;
    memcpy(g.raw, raw, sizeof g.raw);
    (void)psnes_fold(raw, strlen((const char *)raw), (uint8_t *)g.m.heading, sizeof g.m.heading);
}

/* 1 when the core's EDIT holds the city's name */
static int holds_name(void)
{
    W16qEdit e;
    size_t n = strlen(g.raw);
    return g.edit != 0u && w16q_edit(g.edit, &e) && e.len == n && memcmp(e.text, g.raw, n) == 0;
}

static void end(void)
{
    int depth = g.depth;
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.depth = depth;
    g.generation = generation;
    g.m.cell = PSNES_NAME_KEEP_CELL;
}

static int active(void)
{
    W16qWnd w;
    return g.m.kind != PSNES_NAME_NONE && g.window != 0u && g.edit != 0u && g.edit_ready &&
           w16q_active() == g.window && w16q_wnd(g.window, &w) && w.shown && w.enabled;
}
#endif

void psnes_name_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    W16qWnd w;
    if (g.m.kind == PSNES_NAME_NONE) return;
    if (e->type == OBS_DLG_CREATE && e->u.create.tmpl == 137u && g.window == 0u && g.depth == g.owner) {
        g.window = e->hwnd;
    } else if (e->type == OBS_EDIT && g.window != 0u && w16q_wnd(e->hwnd, &w) && w.parent == g.window &&
               w.id == 103u) {
        g.edit = e->hwnd;
        if (e->u.edit.what == OBS_EDIT_SEL) g.edit_ready = 1;
        read_edit();
    } else if (e->type == OBS_FOCUS && g.edit != 0u && (e->hwnd == g.edit || e->u.act.other == g.edit)) {
        read_edit();
        g.m.focus = e->hwnd == g.edit;  /* OBS_FOCUS precedes the EDIT's own focus handling */
    } else if (e->type == OBS_WND_DESTROY && e->hwnd != 0u && (e->hwnd == g.window || e->hwnd == g.edit)) {
        g.window = g.edit = 0u;
        g.edit_ready = 0;
        g.pending = 0;
        g.generation++;
    }
#else
    (void)e;
#endif
}

void psnes_name_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->id != OBS_P_PromptCityName) return;
    if (p->phase == OBS_ENTER) {
        g.depth++;
        if (g.m.kind == PSNES_NAME_NONE && (p->ra == 0x10400104u || p->ra == 0x10305F84u)) {
            end();
            g.m.kind = p->ra == 0x10400104u ? PSNES_NAME_FOUND : PSNES_NAME_RENAME;
            g.owner = g.depth;
            read_city((int16_t)w16q_arg16(p, 0));
        }
    } else {
        OBS_AT_EXIT(OBS_P_PromptCityName);
        if (g.m.kind != PSNES_NAME_NONE && g.depth == g.owner) end();
        if (g.depth > 0) g.depth--;
    }
#else
    (void)p;
#endif
}

int psnes_name_ready(void)
{
#if CIV_OBSERVER
    return active();
#else
    return 0;
#endif
}

#if CIV_OBSERVER
static int character(unsigned ch, HostEvent *out)
{
    memset(out, 0, sizeof *out);
    out[0].type = HOST_EV_CHAR;
    out[0].ch = (uint16_t)(0x8000u | ch);
    return 1;
}

static void queue(int id)
{
    g.pending = id;
    g.expires = w16q_now_us() + EXPIRES_US;
    g.seq_n = g.seq_i = 0;
}

/* the keep arrow: the name at the top kept.  For Rename the core's Cancel (the name stays); for a new city the
 * core's OK with its proposed name (its Cancel there founds no city: 1040:0107), the name typed back into the EDIT
 * first when the text was changed (End, a backspace for each character, the name's characters) */
static void keep(void)
{
    W16qEdit e;
    int i, n = 0;
    if (g.m.kind == PSNES_NAME_RENAME) {
        queue(102);
        return;
    }
    if (g.raw[0] == '\0' || !w16q_edit(g.edit, &e)) return;
    queue(101);
    if (holds_name()) return;
    g.seq[n++] = SEQ_END;
    for (i = 0; i < (int)e.len && n < SEQ_MAX; i++) g.seq[n++] = 8u;
    for (i = 0; g.raw[i] != '\0' && n < SEQ_MAX; i++) g.seq[n++] = (uint8_t)g.raw[i];
    g.seq_n = n;
}
#endif

int psnes_name_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    int cell, k;
    if (max < 1 || !active() || g.pending != 0) return 0;
    if (e->type == HOST_EV_KEYDOWN) {
        if ((e->vk & 255u) == 0x1Bu) queue(102);
        return 0;
    }
    if (e->type == HOST_EV_RBUTTONDOWN) return character(8u, out);
    if (e->type != HOST_EV_MOUSEMOVE && e->type != HOST_EV_LBUTTONDOWN) return 0;
    cell = psnes_name_cell(e->x, e->y);
    if (cell < 0) return 0;
    if (cell != g.m.cell) {
        g.m.cell = cell;
        g.generation++;
    }
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    k = psnes_name_key(cell);
    if (k == PSNES_NAME_KEEP) keep();
    else if (k == PSNES_NAME_ENTER) queue(101);
    else if (k == PSNES_NAME_BACK) return character(8u, out);
    else if (k != 0) return character((unsigned)k, out);
    return 0;
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}

int psnes_name_release(HostEvent *out, int max)
{
#if CIV_OBSERVER
    int id = g.pending;
    if (id == 0) return 0;
    if (!active() || present_profile_visible() != PRESENT_PROFILE_SNES || psnes_view() != PSNES_VIEW_NAME ||
        w16q_now_us() >= g.expires) {
        g.pending = 0;
        return 0;
    }
    if (g.seq_i < g.seq_n) {
        int n = 0;
        while (g.seq_i < g.seq_n && n + 2 <= max) {
            unsigned v = g.seq[g.seq_i++];
            if (v != SEQ_END) {
                n += character(v, out + n);
                continue;
            }
            memset(out + n, 0, 2u * sizeof *out);
            out[n].type = HOST_EV_KEYDOWN;
            out[n].vk = 0x23u;
            out[n].scan = 0x14Fu;
            out[n + 1] = out[n];
            out[n + 1].type = HOST_EV_KEYUP;
            n += 2;
        }
        return n;
    }
    if (g.seq_n != 0 && !holds_name()) return 0;  /* the typed name not in the EDIT yet */
    g.pending = 0;
    g.seq_n = 0;
    return core_click(control((unsigned)id), out, max);
#else
    (void)out;
    (void)max;
    return 0;
#endif
}
