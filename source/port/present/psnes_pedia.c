/*
 * psnes_pedia.c - the SNES graphics' Civilopedia: the observer bridge (psnes_pedia.h; docs/snes-graphics-record.md 33).
 *
 * The bridge follows the core's Civilopedia as pamiga_pedia.c does.  ShowCivilopediaSection's list dialog (template
 * 130, its LISTBOX 103 shown) is the index: its items are the list's, each placed by its string in g_pediaItemsCopy
 * and the sections' ids and ends (pdos_pedia_core_pos inverted), its title the section's item of the map window's
 * Civilopedia menu.  ShowPediaEntry's category and index are the entry, TextBoxSetup's text (from ShowTextByName
 * 1068:1EFA) and ShowPediaEntry's DrawScreenText / DrawTextInRect its lines, RunPediaModalLoop's start (1068:125C
 * page A, 1068:1B6F page B) a page complete; an advance's panels are the core's rules (g_advancePrerequisites, the
 * units' and the improvements' required advance).  The choice is made in the core's list (psnes_production.c's
 * steps), a page ends with the core's Return.  The pages are psnes_pedia_page.c.  Nothing of the core is written.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "dos/pdos_scn_pedia.h"
#include "input.h"
#include "map/pmap.h"
#include "pamiga_core.h"
#include "profile.h"
#include "psnes_names.h"
#include "psnes_pedia.h"
#include "psnes_profile.h"
#include "w16_obs.h"

#define PA_ADVANCE_PREREQ 0x14201894u   /* g_advancePrerequisites [72] {int8 prereq1, prereq2} */
#define RA_TEXT 0x10681EFAu             /* TextBoxSetup from ShowTextByName */
#define RA_WAIT_A 0x1068125Cu           /* RunPediaModalLoop: page A */
#define RA_WAIT_B 0x10681B6Fu           /* page B */
#define RA_DETAIL_FIRST 0x10680BB5u     /* ShowPediaEntry's DrawScreenText calls */
#define RA_DETAIL_LAST 0x10681B28u
#define RA_DETAIL_RECT 0x10681828u      /* its DrawTextInRect of g_messageText */
#define EXPIRES_US 8000000u             /* a queued choice given up (the Complete list's 172 items, a key each) */
#define CLICK_US 200000u                /* a clicked line shown red before the core's button */
#define TEXT_MAX 2048

static struct {
    int section, entry, page, valid, display, waiting, sent, list_ready, built;
    int pending, action, stage;
    int nstaged, last_y, details;       /* the page's lines as the core draws them */
    char staged[PSNES_PEDIA_LINES][PSNES_PEDIA_COLS + 1];
    uint16_t list_dialog, entry_dialog, page_dialog, list;
    uint32_t changes, sent_change, generation;
    uint64_t due, expires;
    PsnesPediaModel m;
} g;

void psnes_pedia_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
    g.pending = -1;
}

const PsnesPediaModel *psnes_pedia_model(void)
{
    return &g.m;
}

uint32_t psnes_pedia_generation(void)
{
    return g.generation;
}

#if CIV_OBSERVER
static uint32_t pointer(uint32_t at, int *ok)
{
    int valid = 1;
    uint32_t v = w16q_rd32((vptr_t)at, &valid);
    *ok = *ok && valid;
    return v;
}

/* a core string (NUL-ended in its segment) into raw: its length, or -1 when it cannot be read or is too long */
static int core_raw(uint32_t at, uint8_t *raw, unsigned cap)
{
    unsigned n;
    int ok = 1;
    for (n = 0; n < cap; n++) {
        raw[n] = w16q_rd8((vptr_t)((at & 0xFFFF0000u) | ((at + n) & 0xFFFFu)), &ok);
        if (!ok) return -1;
        if (raw[n] == 0u) return (int)n;
    }
    return -1;
}

/* raw folded to 20h..7Eh into out (cap bytes with the NUL), CR and LF kept */
static void fold(const uint8_t *raw, size_t n, char *out, size_t cap)
{
    size_t i, w = 0;
    for (i = 0; i < n; i++) {
        const char *r = raw[i] == 0x0Du ? "\r" : raw[i] == 0x0Au ? "\n" : pdos_fold_byte(raw[i]);
        size_t len = strlen(r);
        if (w + len + 1u > cap) break;
        memcpy(out + w, r, len);
        w += len;
    }
    out[w] = '\0';
    (void)psnes_names_swap(out, cap);   /* the Zulus as the edition's Japanese (record 42) */
}

static int core_text(uint32_t at, char *out, size_t cap)
{
    uint8_t raw[128];
    int n = core_raw(at, raw, sizeof raw);
    if (n < 0) return 0;
    fold(raw, (size_t)n, out, cap);
    return 1;
}

static uint16_t control(uint16_t window, unsigned id)
{
    uint16_t h;
    int n = 0;
    for (h = w16q_wnd_first(window); h != 0u && n++ < 128; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}

static int own_window(uint16_t window)
{
    W16qWnd w;
    return window != 0u && w16q_active() == window && w16q_wnd(window, &w) && w.shown && w.enabled;
}

/* the index's title: the section's item of the map window's Civilopedia menu (Complete, a separator, the others) */
static void title(int section)
{
    W16Rect bar, items[16];
    W16qMenuItem it;
    uint16_t hm = 0u, popup = 0u;
    const PmapMap *map = pmap_map_current();
    int n, i;
    strcpy(g.m.title, "Civilopedia");
    if (map == NULL || map->hwnd == 0u || (n = w16q_menu_bar(map->hwnd, &hm, &bar, items, 16)) <= 0) return;
    for (i = 0; i < n && popup == 0u; i++)
        if (w16q_menu_item(hm, i, &it) && (it.flags & 0x10u) != 0u && strstr(it.text, "pedia") != NULL) popup = it.id;
    if (popup != 0u && w16q_menu_item(popup, section == 0 ? 0 : section + 1, &it) && (it.flags & 0x800u) == 0u &&
        it.text[0] != '\0')
        fold((const uint8_t *)it.text, strlen(it.text), g.m.title, sizeof g.m.title);
}

/* the list's position p as the item's category and number (OnCivilopediaListSelect 1068:05C3..05F6) */
static void place(int p, const int16_t ids[5], const int16_t ends[5], int count, PsnesPediaItem *it)
{
    int di, cat, item;
    for (di = 0; di < 5; di++) {
        int base = di > 0 ? ends[di - 1] : 0;
        if (di > 0 && base >= count) break;
        if (p >= base && p < ends[di] && pdos_pedia_from_core(ids[di], p - base, &cat, &item) &&
            cat <= PSNES_PEDIA_CONCEPT) {
            it->cat = (int8_t)cat;
            it->id = (int16_t)item;
            return;
        }
    }
}

/* the index from the core's list: its items in its order, each with its category and number */
static int snapshot(void)
{
    static uint8_t raw[PSNES_PEDIA_ITEMS][64];
    static uint8_t used[PSNES_PEDIA_ITEMS];
    int16_t ids[5], ends[5];
    uint32_t base;
    int ok = 1, count, n, i, p, human;
    for (i = 0; i < 5; i++) {
        ids[i] = (int16_t)core_word(PA_g_pediaSectionIds + 2u * (unsigned)i, &ok);
        ends[i] = (int16_t)core_word(PA_g_pediaSectionEnds + 2u * (unsigned)i, &ok);
    }
    count = core_word(PA_g_pediaEntryCount, &ok);
    human = core_word(PA_g_humanPlayer, &ok);
    n = w16q_lb_count(g.list);
    if (!ok || count < 1 || count > PSNES_PEDIA_ITEMS || n < 1 || n > PSNES_PEDIA_ITEMS) return 0;
    base = pointer(PA_g_pediaItemsCopy, &ok);
    for (p = 0; p < count; p++) {
        uint32_t at = pointer((base & 0xFFFF0000u) | ((base + 4u * (unsigned)p) & 0xFFFFu), &ok);
        if (!ok || core_raw(at, raw[p], sizeof raw[p]) < 0) return 0;
        used[p] = 0;
    }
    for (i = 0; i < n; i++) {
        char text[128];
        PsnesPediaItem *it = &g.m.item[i];
        int len = w16q_lb_item(g.list, i, text, (int)sizeof text);
        if (len < 0 || len >= (int)sizeof text - 1) return 0;
        text[len] = '\0';
        fold((const uint8_t *)text, (size_t)len, it->name, sizeof it->name);
        it->cat = -1;
        it->id = -1;
        for (p = 0; p < count; p++)
            if (!used[p] && strcmp(text, (const char *)raw[p]) == 0) {
                used[p] = 1;
                place(p, ids, ends, count, it);
                break;
            }
    }
    g.m.kind = PSNES_PEDIA_INDEX;
    g.m.civ = human >= 0 && human <= 7 ? human : 0;
    g.m.count = n;
    psnes_pedia_clamp(&g.m);
    g.generation++;
    return 1;
}

/* an advance's panels from the core's rules */
static int rules(void)
{
    int8_t prereq[72][2];
    int16_t unit_req[28], impr_req[46];
    uint8_t b[2 * 72];
    int i, ok = 1;
    if (w16q_read((vptr_t)PA_ADVANCE_PREREQ, b, sizeof b) != sizeof b) return 0;
    for (i = 0; i < 72; i++) {
        prereq[i][0] = (int8_t)b[2 * i];
        prereq[i][1] = (int8_t)b[2 * i + 1];
    }
    for (i = 0; i < 28; i++) unit_req[i] = (int16_t)core_word(PA_g_unitTypes + 22u * (unsigned)i + 0x14u, &ok);
    for (i = 0; i < 46; i++) impr_req[i] = (int16_t)core_word(PA_g_improvementTypes + 6u * (unsigned)i + 4u, &ok);
    if (!ok) return 0;
    psnes_pedia_rules(&g.m, prereq, PSNES_PEDIA_ADVANCES, unit_req, impr_req);
    return 1;
}

/* TextBoxSetup's text (paragraphs ended by CR) as the page's lines */
static void staged_text(uint32_t at)
{
    static uint8_t raw[TEXT_MAX];
    static char text[2 * TEXT_MAX];
    int n = core_raw(at, raw, sizeof raw);
    if (n <= 0) return;
    fold(raw, (size_t)n, text, sizeof text);
    g.nstaged = psnes_pedia_wrap(text, g.staged, g.nstaged, PSNES_PEDIA_LINES);
    g.last_y = -1000;
}

/* a detail line: beside the one before it when the core draws both at one height and they fit, else below */
static void staged_detail(uint32_t at, int y)
{
    char s[2 * PSNES_PEDIA_NAME];
    size_t n;
    if (!core_text(at, s, sizeof s) || s[0] == '\0') return;
    n = g.nstaged > 0 ? strlen(g.staged[g.nstaged - 1]) : 0u;
    if (y >= 0 && y == g.last_y && g.nstaged > 0 && n + 2u + strlen(s) <= PSNES_PEDIA_COLS) {
        strcat(g.staged[g.nstaged - 1], "  ");
        strcat(g.staged[g.nstaged - 1], s);
    } else {
        if (g.details++ == 0 && g.nstaged > 0 && g.nstaged < PSNES_PEDIA_LINES) g.staged[g.nstaged++][0] = '\0';
        g.nstaged = psnes_pedia_wrap(s, g.staged, g.nstaged, PSNES_PEDIA_LINES);
    }
    g.last_y = y;
}

/* the page the core waits on: its lines complete */
static void publish(int page)
{
    g.m.page = page;
    g.m.nlines = g.nstaged;
    memcpy(g.m.line, g.staged, sizeof g.m.line);
    g.m.first = 0;
    g.m.panel = PSNES_PEDIA_ALLOWS;
    g.display = g.waiting = 1;
    g.sent = 0;
    g.generation++;
}

static void restage(void)
{
    g.nstaged = g.details = 0;
    g.last_y = -1000;
    memset(g.staged, 0, sizeof g.staged);
}

static int key(HostEvent *out, int max, unsigned vk, unsigned ch)
{
    if (max < 2) return 0;
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;
    out[0].vk = (uint16_t)vk;
    out[0].scan = (uint16_t)(vk == 0x0Du ? 0x1Cu : vk == 0x26u ? 0x148u : 0x150u);
    out[0].ch = (uint16_t)(ch != 0u ? 0x8000u | ch : 0u);
    out[1] = out[0];
    out[1].type = HOST_EV_KEYUP;
    out[1].ch = 0;
    return 2;
}

/* a click on window h (the list: on its first visible row, a real item; pamiga_pedia.c) */
static int click(uint16_t h, HostEvent *out, int max)
{
    W16qWnd w;
    W16qRgn vis;
    W16Rect r;
    int x, y;
    if (max < 3 || h == 0u || !w16q_wnd(h, &w) || !w.shown || !w.enabled || w16q_wnd_vis(h, &vis) != 0 || !vis.n)
        return 0;
    r = vis.r[0];
    x = (r.l + r.r) / 2;
    y = (r.t + r.b) / 2;
    if (h == g.list) {
        x = w.cr.l + 2;
        y = w.cr.t + 1;
    }
    if (x < r.l || x >= r.r || y < r.t || y >= r.b) return 0;
    return core_click_at(x, y, out);
}

/* the core's button action (101 OK, 102 Exit) for the chosen item, after delay */
static void queue(int action, uint64_t delay)
{
    uint64_t now = w16q_now_us();
    g.pending = g.m.sel;
    g.action = action;
    g.stage = 0;
    g.due = now + delay;
    g.expires = now + EXPIRES_US;
}

static void choose(int sel)
{
    g.m.sel = sel;
    psnes_pedia_clamp(&g.m);
    g.generation++;
}

static int panels(void)
{
    return g.m.entry.cat == PSNES_PEDIA_ADVANCE && g.m.page == 1;
}

static int lines(int by)
{
    g.m.first += by;
    psnes_pedia_clamp(&g.m);
    g.generation++;
    return 0;
}

static int turn(int by)
{
    g.m.panel = (g.m.panel + by + PSNES_PEDIA_PANELS) % PSNES_PEDIA_PANELS;
    g.generation++;
    return 0;
}

/* the next lines or, after the last, the core's Return */
static int more(HostEvent *out, int max)
{
    if (!panels() && g.m.first + PSNES_PEDIA_ROWS < g.m.nlines) return lines(PSNES_PEDIA_ROWS);
    g.sent = 1;
    return key(out, max, 0x0Du, 0x0Du);
}

static int entry_input(const HostEvent *e, HostEvent *out, int max)
{
    unsigned vk = e->vk & 255u;
    int arg = -1;
    if (!g.waiting || g.sent) return 0;
    if (e->type == HOST_EV_KEYDOWN) {
        if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;     /* the modifiers */
        if (panels()) {
            if (vk == 0x25u) return turn(-1);                           /* Left, Right */
            if (vk == 0x27u) return turn(1);
            return more(out, max);
        }
        if (vk == 0x26u) return lines(-1);                              /* Up, Down */
        if (vk == 0x28u) return lines(1);
        if (vk == 0x21u) return lines(-PSNES_PEDIA_ROWS);               /* Page Up, Page Down */
        if (vk == 0x22u) return lines(PSNES_PEDIA_ROWS);
        return more(out, max);
    }
    if (e->type == HOST_EV_RBUTTONDOWN) return more(out, max);
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    switch (psnes_pedia_hit(&g.m, e->x, e->y, &arg)) {
    case PSNES_PEDIA_HIT_TURN: return turn(1);
    case PSNES_PEDIA_HIT_UP: return lines(-1);
    case PSNES_PEDIA_HIT_DOWN: return lines(1);
    case PSNES_PEDIA_HIT_PAGE: return more(out, max);
    default: return 0;
    }
}
#endif

void psnes_pedia_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    W16qWnd w;
    if (e->type == OBS_DLG_CREATE && e->u.create.tmpl == 130u) {
        if (g.entry) g.entry_dialog = e->hwnd;
        else if (g.section) g.list_dialog = e->hwnd;
    }
    if (g.section && e->type == OBS_WND_SHOW && w16q_wnd(e->hwnd, &w) && w.parent == g.list_dialog && w.id == 103u &&
        strcmp(w.cls, "LISTBOX") == 0) {
        g.list = e->hwnd;
        g.list_ready = 1;
        g.built = 0;
        g.pending = -1;
    }
    if (e->type == OBS_WND_HIDE && e->hwnd != 0u && e->hwnd == g.list) {
        g.list_ready = 0;
        g.pending = -1;
    }
    if (e->type == OBS_WND_DESTROY && e->hwnd != 0u) {
        if (e->hwnd == g.list_dialog || e->hwnd == g.list) {
            g.list_ready = g.built = 0;
            g.list = 0;
            g.pending = -1;
            g.generation++;
        }
        if (e->hwnd == g.page_dialog || e->hwnd == g.entry_dialog) {
            g.valid = g.waiting = g.display = 0;
            g.generation++;
        }
    }
    if (e->type == OBS_LB && e->hwnd != 0u && e->hwnd == g.list) g.changes++;
#else
    (void)e;
#endif
}

void psnes_pedia_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->id == OBS_P_ShowCivilopediaSection) {
        if (p->phase == OBS_ENTER) {
            int section = w16q_arg16(p, 0);
            g.section = section >= 0 && section <= 5;
            g.list_dialog = g.list = 0;
            g.list_ready = g.built = 0;
            g.pending = -1;
            g.m.sel = g.m.top = 0;
            if (g.section) title(section);
            g.generation++;
        } else {
            OBS_AT_EXIT(OBS_P_ShowCivilopediaSection);
            g.section = g.list_ready = g.built = 0;
            g.list_dialog = g.list = 0;
            g.pending = -1;
            g.generation++;
        }
    }
    if (p->id == OBS_P_ShowCivilopediaEntry) {
        if (p->phase == OBS_ENTER) {
            g.entry = 1;
            g.entry_dialog = 0;
            g.pending = -1;
        } else {
            OBS_AT_EXIT(OBS_P_ShowCivilopediaEntry);
            g.entry = g.page = g.valid = g.display = g.waiting = 0;
            g.entry_dialog = 0;
            g.generation++;
        }
    }
    if (p->id == OBS_P_ShowPediaEntry) {
        if (p->phase == OBS_ENTER) {
            int ok = 1, cat = -1, item = -1, human = core_word(PA_g_humanPlayer, &ok);
            g.page = 1;
            g.display = g.waiting = g.sent = 0;
            g.pending = -1;
            restage();
            g.page_dialog = (uint16_t)core_word(w16q_arg32(p, 0), &ok);
            g.valid = ok && (g.section || g.entry) &&
                      pdos_pedia_from_core(w16q_arg16(p, 4), w16q_arg16(p, 5), &cat, &item) &&
                      cat <= PSNES_PEDIA_CONCEPT && core_text(w16q_arg32(p, 6), g.m.entry.name, sizeof g.m.entry.name);
            if (g.valid) {
                g.m.kind = PSNES_PEDIA_ENTRY;
                g.m.civ = human >= 0 && human <= 7 ? human : 0;
                g.m.entry.cat = (int8_t)cat;
                g.m.entry.id = (int16_t)item;
                g.valid = rules();
            }
            if (g.valid) {
                publish(0);             /* the frame and the name while the core draws its page */
                g.waiting = 0;
            }
            g.generation++;
        } else {
            OBS_AT_EXIT(OBS_P_ShowPediaEntry);
            g.page = g.valid = g.display = g.waiting = 0;
            g.page_dialog = 0;
            if (g.section) g.list_ready = g.built = 0;
            g.generation++;
        }
    }
    if (p->id == OBS_P_RunPediaModalLoop && g.page && g.valid) {
        if (p->phase == OBS_ENTER) {
            if (p->ra == RA_WAIT_A) publish(0);
            else if (p->ra == RA_WAIT_B) publish(1);
        } else {
            OBS_AT_EXIT(OBS_P_RunPediaModalLoop);
            g.waiting = 0;
            restage();                  /* page B's lines from here */
        }
    }
    if (g.page && g.valid && p->phase == OBS_ENTER) {
        if (p->id == OBS_P_TextBoxSetup && p->ra == RA_TEXT) staged_text(w16q_arg32(p, 0));
        else if (p->id == OBS_P_DrawScreenText && p->ra >= RA_DETAIL_FIRST && p->ra <= RA_DETAIL_LAST)
            staged_detail(w16q_arg32(p, 0), w16q_arg16(p, 3));
        else if (p->id == OBS_P_DrawTextInRect && p->ra == RA_DETAIL_RECT) staged_detail(w16q_arg32(p, 0), -1);
    }
#else
    (void)p;
#endif
}

int psnes_pedia_ready(void)
{
#if CIV_OBSERVER
    if (g.page) return g.valid && g.display && own_window(g.page_dialog);
    if (!g.section || !g.list_ready || !own_window(g.list_dialog)) return 0;
    if (!g.built || w16q_lb_count(g.list) != g.m.count || g.m.kind != PSNES_PEDIA_INDEX) g.built = snapshot();
    return g.built;
#else
    return 0;
#endif
}

int psnes_pedia_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    unsigned vk = e->vk & 255u;
    int arg = -1;
    if (!psnes_pedia_ready()) return 0;
    if (g.page) return entry_input(e, out, max);
    if (g.pending >= 0) return 0;
    if (e->type == HOST_EV_KEYDOWN) {
        if (vk == 0x26u) choose(g.m.sel - 1);                           /* Up, Down */
        else if (vk == 0x28u) choose(g.m.sel + 1);
        else if (vk == 0x21u) choose(g.m.sel - PSNES_PEDIA_SHOWN);      /* Page Up, Page Down */
        else if (vk == 0x22u) choose(g.m.sel + PSNES_PEDIA_SHOWN);
        else if (vk == 0x24u) choose(0);                                /* Home, End */
        else if (vk == 0x23u) choose(g.m.count - 1);
        else if (vk == 0x0Du || vk == 0x20u) queue(101, 0u);
        else if (vk == 0x1Bu || vk == 0x08u) queue(102, 0u);
        return 0;
    }
    if (e->type == HOST_EV_RBUTTONDOWN) {       /* the edition's B */
        queue(102, 0u);
        return 0;
    }
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    switch (psnes_pedia_hit(&g.m, e->x, e->y, &arg)) {
    case PSNES_PEDIA_HIT_LINE:
        choose(arg);
        queue(101, CLICK_US);
        break;
    case PSNES_PEDIA_HIT_UP:
        if (g.m.top > 0) g.m.top--;
        if (g.m.sel >= g.m.top + PSNES_PEDIA_SHOWN) g.m.sel = g.m.top + PSNES_PEDIA_SHOWN - 1;
        g.generation++;
        break;
    case PSNES_PEDIA_HIT_DOWN:
        if (g.m.top + PSNES_PEDIA_SHOWN < g.m.count) g.m.top++;
        if (g.m.sel < g.m.top) g.m.sel = g.m.top;
        g.generation++;
        break;
    default: break;
    }
    return 0;
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}

int psnes_pedia_release(HostEvent *out, int max)
{
#if CIV_OBSERVER
    uint64_t now = w16q_now_us();
    int n, sel;
    if (g.pending < 0) return 0;
    if (g.page || !psnes_pedia_ready() || present_profile_visible() != PRESENT_PROFILE_SNES ||
        psnes_view() != PSNES_VIEW_PEDIA || now >= g.expires) {
        g.pending = -1;
        return 0;
    }
    if (now < g.due) return 0;
    if (g.action == 102) {
        g.pending = -1;
        return click(control(g.list_dialog, 102u), out, max);
    }
    if (g.stage == 0) {
        if (w16q_focus() != g.list) {
            n = click(g.list, out, max);
            if (n != 0) {
                g.stage = 2;
                g.sent_change = g.changes;
            }
            return n;
        }
        g.stage = 1;
    }
    if (w16q_focus() != g.list || (g.stage == 2 && g.changes == g.sent_change)) return 0;
    sel = w16q_lb_sel(g.list);
    if (sel == g.pending) {
        g.pending = -1;
        return click(control(g.list_dialog, 101u), out, max);
    }
    n = key(out, max, sel > g.pending ? 0x26u : 0x28u, 0u);
    if (n != 0) {
        g.stage = 2;
        g.sent_change = g.changes;
    }
    return n;
#else
    (void)out;
    (void)max;
    return 0;
#endif
}
