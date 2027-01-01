/*
 * psnes_leader.c - the SNES graphics' leader audiences (psnes_leader.h; docs/snes-graphics-record.md 29).
 *
 * The audience's machine is a copy taken at the edition's Birth's start; D0:BF6F needs of the game only the leader
 * (checked in the viewer: the 14 screens drawn from that state with only 7E:7621 written; their pictures, frames and
 * colours as in the game).  The text box's tiles (BG1 4-bit tiles at word 1000h, 100h.. the box's) are written into
 * the copy's video RAM, its tile map rows into the work RAM's copy at 7F:0000, which the edition's NMI sends to the
 * video RAM every frame (D0:BC1F).  The quill (object 0 at 7E:009D..009F, C0:0663) is put below the screen: the
 * SNES graphics' only pointer is the mouse's torch (psnes_pointer.h, record 39).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pamiga_core.h"
#include "psnes_leader.h"
#include "psnes_menu.h"
#include "psnes_play.h"
#include "w16_obs.h"

#define CIV_LEADER 0x7621u              /* civilization 1's block +1: its leader */
#define HOSTILE 0x0120u                 /* FFh: the hostile face (D0:EB1E) */
#define QUILL_X 0x009Du                 /* the quill: x, its bit 8, y */
#define QUILL_Y 0x009Fu
#define QUILL_OFF 0xE0u                 /* a y below the 224 lines */
#define MAP 0x10000u                    /* BG1's tile map in the work RAM (7F:0000), 32 x 32 */
#define MAP_ROW 17u                     /* the box's first tile row and column */
#define MAP_COL 1u
#define TILES 0x1000u                   /* BG1's tiles (video RAM words) */
#define TILE0 0x100u                    /* the box's first tile */
#define PRIORITY 0x2000u
#define TURN 0xEB1Eu                    /* D0:EB1E */
#define ROWS_MAX 48
#define CIRCLE_CODE 0x4Eu
#define COIN 0x4Du                      /* the font's coin: the core's '$' */
#define ID_OK 101u
#define ID_OPTION 500u
#define FROM_LEADER 0x1160337Du         /* MenuZ's return in ShowLeaderMessage */

int psnes_leader_of_tribe(int tribe)
{
    if (tribe >= 1 && tribe <= 7) return tribe;
    return tribe >= 9 && tribe <= 15 ? tribe - 1 : 0;
}

/* ---- the copy's machine ------------------------------------------------------------------------------------------ */
int psnes_leader_setup(PsnesMachine *m, int leader)
{
    static const uint8_t k_call[9] = {0xA9, 0x01, 0x00, 0x22, 0x6F, 0xBF, 0xD0, 0x80, 0xFE};
    if (leader < 1 || leader > 14) return 0;
    m->wram[CIV_LEADER] = (uint8_t)leader;
    memcpy(m->wram + PSNES_LEADER_CALL, k_call, sizeof k_call);
    m->cp.pbr = 0x7Eu;
    m->cp.pc = PSNES_LEADER_CALL;
    m->cp.e = 0;
    m->cp.p = 0x04u;                    /* 16-bit A and index registers, the IRQ masked */
    m->cp.d = 0;
    m->cp.dbr = 0;
    m->cp.waiting = m->cp.stopped = 0;
    m->stop_pc = 0;
    m->stopped_at = 0;
    return 1;
}

void psnes_leader_wait(PsnesMachine *m)
{
    m->cp.pbr = (uint8_t)(PSNES_LEADER_LOOP >> 16);
    m->cp.pc = (uint16_t)(PSNES_LEADER_LOOP & 0xFFFFu);
    m->stop_pc = 0;
    m->stopped_at = 0;
}

int psnes_leader_turn(PsnesMachine *m)
{
    uint16_t s = m->cp.s;
    uint16_t back = (uint16_t)((PSNES_LEADER_LOOP - 1u) & 0xFFFFu);   /* RTS: to the loop */
    if (s < 2u || s >= 0x2000u) return 0;
    m->wram[s] = (uint8_t)(back >> 8);
    m->wram[s - 1u] = (uint8_t)back;
    m->cp.s = (uint16_t)(s - 2u);
    m->cp.pbr = (uint8_t)(PSNES_LEADER_LOOP >> 16);
    m->cp.pc = TURN;
    m->stop_pc = PSNES_LEADER_WAIT;
    m->stopped_at = 0;
    return 1;
}

int psnes_leader_hostile(const PsnesMachine *m)
{
    return m->wram[HOSTILE] != 0u;
}

/* ---- the speech's rows ----------------------------------------------------------------------------------------- */
typedef struct Rows {
    int n;
    char text[ROWS_MAX][PSNES_LEADER_COLS + 1];
    int option[ROWS_MAX];
} Rows;

/* s's lines (at most 30 letters: broken at its '\n's, else at the last blank that fits, a longer word at the
 * letter), a paragraph's later lines after `indent` blanks */
static void add(Rows *r, const char *s, int option, int indent)
{
    int i = 0, len = (int)strlen(s), cont = 0;
    while (r->n < ROWS_MAX) {
        int lead = cont ? indent : 0, room = PSNES_LEADER_COLS - lead, end = i, cut = -1, w;
        char *t = r->text[r->n];
        while (end < len && s[end] != '\n' && end - i < room) {
            if (s[end] == ' ') cut = end;
            end++;
        }
        if (end < len && s[end] != '\n' && s[end] != ' ' && cut > i) end = cut;
        memset(t, ' ', (size_t)lead);
        memcpy(t + lead, s + i, (size_t)(end - i));
        w = lead + end - i;
        while (w > 0 && t[w - 1] == ' ') w--;
        t[w] = '\0';
        r->option[r->n++] = option;
        if (end >= len || (s[end] == '\n' && end + 1 >= len)) break;
        cont = s[end] != '\n';
        i = end + (s[end] == ' ' || s[end] == '\n');
        while (cont && i < len && s[i] == ' ') i++;
        if (i >= len) break;
    }
}

static void rows_of(const PsnesDialogModel *t, Rows *r, int *title)
{
    char line[PSNES_DLG_OPTION + 2];
    int k, first;
    r->n = 0;
    add(r, t->title, -1, 0);
    /* no empty lines before or after the text */
    for (first = 0; first < r->n && r->text[first][0] == '\0'; first++) {
    }
    if (first > 0) {
        memmove(r->text, r->text + first, (size_t)(r->n - first) * sizeof r->text[0]);
        memmove(r->option, r->option + first, (size_t)(r->n - first) * sizeof r->option[0]);
        r->n -= first;
    }
    while (r->n > 0 && r->text[r->n - 1][0] == '\0') r->n--;
    *title = r->n;
    for (k = 0; k < t->n && k < PSNES_DLG_OPTIONS; k++) {
        if (t->disabled >> k & 1u) continue;
        line[0] = PSNES_LEADER_CIRCLE;
        line[1] = ' ';
        memcpy(line + 2, t->option[k], PSNES_DLG_OPTION);
        line[sizeof line - 1u] = '\0';
        add(r, line, k, 2);
    }
}

int psnes_leader_pages(const PsnesDialogModel *t, int k, int sel, PsnesLeaderPage *out)
{
    static Rows r;
    int title, opts, last, texts, pages, i, from, count;
    memset(out, 0, sizeof *out);
    rows_of(t, &r, &title);
    opts = r.n - title;
    if (r.n <= PSNES_LEADER_ROWS) {
        last = 0;
    } else if (opts <= PSNES_LEADER_ROWS) {
        last = title - (PSNES_LEADER_ROWS - opts);   /* the last page's first row */
    } else {
        last = title;
    }
    /* the pages before the last: five rows each from the first (the last page may repeat some of their rows) */
    texts = (last + PSNES_LEADER_ROWS - 1) / PSNES_LEADER_ROWS;
    pages = texts + 1;
    if (k < 0) k = 0;
    if (k >= pages) k = pages - 1;
    if (k < texts) {
        from = k * PSNES_LEADER_ROWS;
        count = title - from < PSNES_LEADER_ROWS ? title - from : PSNES_LEADER_ROWS;
        out->more = 1;
    } else if (opts <= PSNES_LEADER_ROWS) {
        from = last;
        count = r.n - last;
    } else {
        /* the options alone are more than the box: whole options from the first that show the chosen one */
        int first = -1, end = -1;
        for (i = title; i < r.n; i++)
            if (r.option[i] == sel) {
                if (first < 0) first = i;
                end = i;
            }
        from = title;
        while (end >= from + PSNES_LEADER_ROWS && from < first) {
            int o = r.option[from];
            while (from < r.n && r.option[from] == o) from++;
        }
        count = r.n - from < PSNES_LEADER_ROWS ? r.n - from : PSNES_LEADER_ROWS;
    }
    for (i = 0; i < count && i < PSNES_LEADER_ROWS; i++) {
        memcpy(out->row[i], r.text[from + i], sizeof out->row[i]);
        out->option[i] = r.option[from + i];
    }
    out->rows = i;
    return pages;
}

/* ---- the box in the copy --------------------------------------------------------------------------------------- */
static unsigned code_of(int c)
{
    if (c == PSNES_LEADER_CIRCLE) return CIRCLE_CODE;
    return c == '$' ? COIN : psnes_font_code(c);
}

void psnes_leader_write(PsnesMachine *m, const uint8_t *rom, const PsnesLeaderPage *p, int sel)
{
    unsigned r, half, col, y, x;
    int rows = p != NULL ? p->rows : 0;
    for (r = 0; r < PSNES_LEADER_ROWS; r++) {
        size_t len = (int)r < rows ? strlen(p->row[r]) : 0u;
        int on = (int)r < rows && sel >= 0 && p->option[r] == sel;
        for (half = 0; half < 2u; half++)
            for (col = 0; col < PSNES_LEADER_COLS; col++) {
                unsigned tile = TILE0 + (2u * r + half) * PSNES_LEADER_COLS + col;
                unsigned code = col < len && rom != NULL ? code_of((unsigned char)p->row[r][col]) : 0u;
                uint16_t *t = m->ppu.vram + ((TILES + tile * 16u) & 0x7FFFu);
                uint32_t at = MAP + ((MAP_ROW + 2u * r + half) * 32u + MAP_COL + col) * 2u;
                uint16_t e = (uint16_t)(PRIORITY | (on ? 0x0400u : 0u) | tile);
                for (y = 0; y < 8u; y++) {
                    unsigned p0 = 0, p1 = 0;
                    for (x = 0; x < 8u; x++) {
                        unsigned v = code != 0u ? psnes_glyph_px(rom, code, x, half * 8u + y) : 0u;
                        unsigned c = v == 1u ? 1u : v == 2u ? 2u : 3u;    /* letter, shadow, the box */
                        p0 |= (c & 1u) << (7u - x);
                        p1 |= (c >> 1 & 1u) << (7u - x);
                    }
                    t[y] = (uint16_t)(p0 | p1 << 8);
                    t[8u + y] = 0;
                }
                m->wram[at] = (uint8_t)e;
                m->wram[at + 1u] = (uint8_t)(e >> 8);
            }
    }
    m->wram[QUILL_X] = 0u;
    m->wram[QUILL_X + 1u] = 0u;
    m->wram[QUILL_Y] = QUILL_OFF;
}

int psnes_leader_hit(const PsnesLeaderPage *p, int32_t x, int32_t y)
{
    int32_t r;
    if (x < PSNES_LEADER_X || x >= PSNES_LEADER_X + 8 * PSNES_LEADER_COLS || y < PSNES_LEADER_Y ||
        y >= PSNES_LEADER_Y + 16 * PSNES_LEADER_ROWS)
        return PSNES_LEADER_HIT_OUT;
    r = (y - PSNES_LEADER_Y) / 16;
    if (r < p->rows && p->option[r] >= 0) return p->option[r];
    return PSNES_LEADER_HIT_BOX;
}

/* ---- the core's audience --------------------------------------------------------------------------------------- */
static struct {
    int active;                         /* LoadLeaderScreen .. CloseLeaderScreen */
    int menus, owner;                   /* MenuZ's nesting; the speech's (0: none) */
    int page;
    uint32_t generation, speech;
    PsnesLeaderModel m;
} g;

void psnes_leader_reset(void)
{
    uint32_t generation = g.generation + 1u, speech = g.speech + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
    g.speech = speech;
}

void psnes_leader_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->id == OBS_P_LoadLeaderScreen) {
        if (p->phase == OBS_ENTER) {
            int ok = 1, civ = w16q_arg16(p, 0), tribe;
            tribe = civ >= 1 && civ <= 7 ? core_word(PA_g_playerCivId + 2u * (unsigned)civ, &ok) : -1;
            g.m.civ = civ;
            g.m.leader = ok ? psnes_leader_of_tribe(tribe) : 0;
            g.active = g.m.leader != 0;
            g.m.speech = 0;
            g.owner = 0;
            g.generation++;
        } else {
            OBS_AT_EXIT(OBS_P_LoadLeaderScreen);
        }
        return;
    }
    if (p->id == OBS_P_CloseLeaderScreen || p->id == OBS_P_EndLeaderAudience) {     /* their entries only */
        g.active = 0;
        g.m.speech = 0;
        return;
    }
    if (p->id != OBS_P_MenuZ) return;
    if (p->phase == OBS_ENTER) {
        g.menus++;
        if (g.active && g.owner == 0 && p->ra == FROM_LEADER && psnes_dialog_menuz(p, &g.m.text)) {
            g.owner = g.menus;
            g.m.speech = 1;
            g.page = 0;
            g.speech++;
        }
    } else {
        OBS_AT_EXIT(OBS_P_MenuZ);
        if (g.owner != 0 && g.menus == g.owner) {
            g.owner = 0;
            g.m.speech = 0;
            g.speech++;
        }
        if (g.menus > 0) g.menus--;
    }
#else
    (void)p;
#endif
}

#if CIV_OBSERVER
static uint16_t window(void)
{
    int ok = 1;
    uint32_t port = w16q_rd32((vptr_t)PA_g_leaderDialog, &ok);
    uint16_t h = ok && port != 0u ? (uint16_t)core_word(port, &ok) : 0u;
    return ok ? h : 0u;
}

static uint16_t child(uint16_t parent, unsigned id)
{
    uint16_t h;
    int n = 0;
    for (h = w16q_wnd_first(parent); h != 0u && n++ < 128; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}
#endif

int psnes_leader_ready(void)
{
#if CIV_OBSERVER
    W16qWnd w;
    uint16_t h;
    if (!g.active) return 0;
    h = window();
    return h != 0u && w16q_active() == h && w16q_wnd(h, &w) && w.shown;
#else
    return 0;
#endif
}

const PsnesLeaderModel *psnes_leader_model(void)
{
    return &g.m;
}

uint32_t psnes_leader_generation(void)
{
    return g.generation;
}

uint32_t psnes_leader_speech(void)
{
    return g.speech;
}

int psnes_leader_sel(void)
{
#if CIV_OBSERVER
    int ok = 1, sel;
    if (!g.m.speech) return -1;
    sel = core_word(PA_g_menuSelection, &ok);
    return ok ? sel : -1;
#else
    return -1;
#endif
}

int psnes_leader_mood(void)
{
#if CIV_OBSERVER
    int ok = 1, mood = core_word(PA_g_leaderMood, &ok);
    return ok ? mood : -1;
#else
    return -1;
#endif
}

int psnes_leader_page(void)
{
    return g.page;
}

int psnes_leader_paging(void)
{
    PsnesLeaderPage pg;
    if (!g.m.speech) return 0;
    return g.page < psnes_leader_pages(&g.m.text, g.page, psnes_leader_sel(), &pg) - 1;
}

void psnes_leader_next(void)
{
    if (psnes_leader_paging()) g.page++;
}

int psnes_leader_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    PsnesLeaderPage pg;
    int hit, sel, n = 0;
    uint16_t h;
    if (e->type != HOST_EV_LBUTTONDOWN || !g.m.speech) return 0;
    if (psnes_leader_paging()) {
        g.page++;
        return 0;
    }
    sel = psnes_leader_sel();
    (void)psnes_leader_pages(&g.m.text, g.page, sel, &pg);
    hit = psnes_leader_hit(&pg, e->x, e->y);
    h = g.m.text.hwnd;
    if (hit >= 0 && hit != sel) n = core_click(child(h, ID_OPTION + (unsigned)hit), out, max);
    else if (hit >= 0 || (hit == PSNES_LEADER_HIT_BOX && g.m.text.n == 0)) n = core_click(child(h, ID_OK), out, max);
    return n > 0 ? n : 0;
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}
