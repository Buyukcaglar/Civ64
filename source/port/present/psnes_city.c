/*
 * psnes_city.c - the SNES graphics' city screen: the observer bridge (psnes_city.h; docs/snes-graphics-record.md 18,
 * 19, 20).
 *
 * The bridge reads the core's city at the core's complete draw of its window (CopyPortToWindow at 1030:571A, as
 * pamiga_city.c), with the square yields and the happiness stages the core computes for that draw, keeps the page
 * shown and the City Menu, and maps the pages' controls to the core's keys and clicks; the core's buy and sell
 * questions are read at their MenuZ and answered with the core's own buttons (record 22).  The pages themselves are
 * psnes_city_page.c.  Nothing of the core is written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "input.h"
#include "map/pmap.h"
#include "pamiga_core.h"
#include "profile.h"
#include "psnes_city.h"
#include "psnes_names.h"
#include "psnes_profile.h"
#include "w16_obs.h"

/* ---- the observer bridge ----------------------------------------------------------------------------------- */
#define SALE_US 5000000u
#define SALE_CLICK_US 200000u           /* a clicked answer shown red before the core's OK */

static struct {
    int active, nested, opening, ready, index, sold, human;
    uint16_t window;
    uint32_t generation;
    PsnesCityModel m;
    int top, utop, page, menu_open, menu_sel;   /* the page's state (page: kept from city to city) */
    int capture;                        /* the square whose yields the core is adding (-1: none) */
    int8_t yields[PSNES_CITY_SQUARES][3];
    uint8_t yield_mask[PSNES_CITY_SQUARES];
    int stage[PSNES_CITY_STAGES][2];    /* the happiness stages of the core's draw */
    unsigned stage_mask;
    int list_count, list_scroll, list_valid, list_slots[PSNES_CITY_BUILDINGS];
    uint32_t list_generation, sale_generation;
    int sale_slot, sale_wait;
    uint16_t sale_window;
    uint64_t sale_expires;
    struct {                            /* the core's buy or sell question (record 22) */
        int kind, depth, owner, menus, owner_menu, valid, ready, yes, building;
        int pending, row, stage, core_sel;
        uint32_t polls, sent_poll;
        uint16_t window;
        uint64_t due, expires;
    } q;
    PsnesCityModel qm;                  /* the question's text as read (its q_ fields) */
} g;

void psnes_city_reset(void)
{
    uint32_t generation = g.generation + 1u;
    int page = g.page;
    memset(&g, 0, sizeof g);
    g.index = g.sale_slot = g.capture = g.q.row = -1;
    g.generation = generation;
    g.page = page;
    g.m.page = page;
}

const PsnesCityModel *psnes_city_model(void)
{
    return &g.m;
}

uint32_t psnes_city_generation(void)
{
    return g.generation;
}

#if CIV_OBSERVER
static int le16(const uint8_t *p)
{
    return (int16_t)(uint16_t)(p[0] | p[1] << 8);
}

static uint32_t le32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int rd(uint32_t at, void *b, uint32_t n)
{
    return w16q_read((vptr_t)at, b, n) == n;
}

static int word(uint32_t at, int *ok)
{
    return (int16_t)w16q_rd16((vptr_t)at, ok);
}

/* the page's state into the model (the lists' first lines clamped), a new generation */
static void sync(void)
{
    int last = g.m.nbuild - PSNES_CITY_ROWS;
    if (g.top > last) g.top = last;
    if (g.top < 0) g.top = 0;
    last = g.m.npresent - PSNES_CITY_LINES;
    if (g.utop > last) g.utop = last;
    if (g.utop < 0) g.utop = 0;
    g.m.top = g.top;
    g.m.utop = g.utop;
    g.m.page = g.page;
    g.m.menu_open = g.menu_open;
    g.m.menu_sel = g.menu_sel;
    g.m.question = g.q.valid && g.q.ready ? g.q.kind : PSNES_CITY_Q_NONE;
    g.m.q_options = g.qm.q_options;
    g.m.q_disorder = g.qm.q_disorder;
    g.m.q_cost = g.qm.q_cost;
    g.m.q_gold = g.qm.q_gold;
    memcpy(g.m.q_name, g.qm.q_name, sizeof g.m.q_name);
    g.m.q_yes = g.q.yes;
    g.m.q_building = g.q.building;
    g.generation++;
}

/* a city name folded to 20h..7Eh into out */
static void fold(const char *s, char out[PSNES_CITY_NAME])
{
    size_t n = psnes_fold((const uint8_t *)s, strlen(s), (uint8_t *)out, PSNES_CITY_NAME - 1u);
    out[n] = '\0';
}

/* the City and Armed Forces Displays' part of the snapshot: the stores and totals (pamiga_city.c's), the squares
 * with the yields captured for this draw, the trade routes' cities and the units in the city */
static int city_page(PsnesCityModel *v, const PmapSrc *map, const uint8_t rec[28], const uint8_t scratch[54],
                     int mult, int *ok)
{
    int gov = word(PA_g_government + 2u * (unsigned)v->owner, ok), cx = rec[4], cy = rec[5], k, i;
    v->food = le16(rec + 12);
    v->food_box = (v->size + 1) * mult;
    v->food_yield = le16(scratch + 40);
    v->shield_yield = le16(scratch + 42);
    v->support = le16(scratch + 32);
    v->trade_yield = le16(scratch + 44);
    v->corruption = le16(scratch + 34);
    v->luxury = le16(scratch + 46);
    v->tax = le16(scratch + 36);
    v->science = le16(scratch + 52);
    v->consumption = 2 * v->size + (gov > 1 ? 2 : 1) * le16(scratch + 30);
    v->worked = le32(rec + 16) & 0x001FFFFFu;
    v->panel = word(PA_g_cityInfoPanelMode, ok);
    v->buildings = le32(rec) & 0x00FFFFFFu;
    v->stages_ok = v->panel == 1 && g.stage_mask == 31u;
    for (i = 0; i < PSNES_CITY_STAGES && v->stages_ok; i++) {
        const int *s = g.stage[i];
        if (s[0] < 0 || s[1] < 0 || s[0] + s[1] + v->specialists > v->size) v->stages_ok = 0;
        else memcpy(v->stage[i], s, sizeof v->stage[i]);
    }
    if (cx >= 80 || cy >= 50 || gov < 0 || gov > 5 || v->food < -999 || v->food > 2000 || v->food_yield < 0 ||
        v->food_yield > 999 || v->trade_yield < 0 || v->trade_yield > 999 || v->corruption < 0 ||
        v->corruption > 999 || v->luxury < 0 || v->luxury > 999 || v->tax < 0 || v->tax > 999 ||
        v->science < 0 || v->science > 999 || v->consumption < 0 || v->consumption > 999)
        return 0;
    for (k = 0; k < PSNES_CITY_SQUARES; k++) {
        int dx = word(PA_g_cityRadiusDX + 2u * (unsigned)k, ok), dy = word(PA_g_cityRadiusDY + 2u * (unsigned)k, ok);
        if (dx < -2 || dx > 2 || dy < -2 || dy > 2) return 0;
        v->dx[k] = (int8_t)dx;
        v->dy[k] = (int8_t)dy;
        if (cy + dy >= 0 && cy + dy < 50) {
            psnes_map_sq(&v->sq[k], map, (cx + dx + 80) % 80, cy + dy);
        } else {
            memset(&v->sq[k], 0, sizeof v->sq[k]);
            v->sq[k].black = 1;
            v->sq[k].ci = -1;
        }
        if (g.yield_mask[k] == 7u) memcpy(v->yields[k], g.yields[k], sizeof v->yields[k]);
        else v->yields[k][0] = v->yields[k][1] = v->yields[k][2] = -1;
    }
    for (i = 0; i < 3; i++)
        if (rec[23 + i] < 128u) fold(map->name(map, map->city(map, rec[23 + i])[22]), v->route[v->nroutes++]);
    for (i = 0; i < 128 && v->npresent < PSNES_CITY_PRESENT; i++) {
        const uint8_t *u = map->unit(map, v->owner, i);
        if (u[3] < 28u && u[1] == (unsigned)cx && u[2] == (unsigned)cy) {
            PsnesCityUnit *p = &v->present[v->npresent++];
            p->type = u[3];
            p->flags = u[0];
            if (u[11] < 128u) fold(map->name(map, map->city(map, u[11])[22]), p->home);
            /* martial law (government below 4): the first three units able to attack (pamiga_city.c) */
            if (gov < 4 && le16(map->unit_types + 22 * u[3] + 8) != 0 && v->nhappy_units < 3)
                v->happy_unit[v->nhappy_units++] = u[3];
        }
    }
    return 1;
}

/* the city at the core's complete draw (pamiga_city.c's snapshot, the page's part of it) */
static int snapshot(PsnesCityModel *v, int index)
{
    const PmapSrc *map = pmap_src_live();
    uint8_t rec[28], scratch[54], raw[33];
    int ok = 1, i, cost, mult = 10, shields, support, owner;
    uint32_t b;
    if (map->human < 0 || map->human > 7 || !rd(PA_g_cities + 28u * (unsigned)index, rec, sizeof rec) ||
        !rd(PA_g_unhappyOverflow, scratch, sizeof scratch))
        return 0;
    if (le16(scratch + 4) != index || rec[6] == 255u || rec[7] == 0u || rec[7] > 127u || rec[11] > 7u) return 0;
    memset(v, 0, sizeof *v);
    owner = rec[11];
    v->owner = owner;
    v->size = rec[7];
    b = le32(rec);
    v->specialists = (int)(le32(rec + 16) >> 26);
    v->specialist_types = (uint16_t)le16(rec + 20);
    v->stored = le16(rec + 14);
    v->production = (int8_t)rec[9];
    v->happy = le16(scratch + 48);
    v->unhappy = le16(scratch + 50);
    shields = le16(scratch + 42);
    support = le16(scratch + 32);
    if (v->specialists > v->size || v->happy < 0 || v->unhappy < 0 ||
        v->happy + v->unhappy + v->specialists > v->size || shields < 0 || shields > 999 || support < 0 ||
        support > 999 || v->stored < 0 || v->stored > 2000)
        return 0;
    v->surplus = shields - support;
    v->year = word(PA_g_gameYear, &ok);
    raw[32] = 0;
    if (!rd(PA_g_cityNames + 32u * rec[22], raw, 32)) return 0;
    {
        size_t n = psnes_fold(raw, strlen((const char *)raw), (uint8_t *)v->name, sizeof v->name - 1u);
        v->name[n] = '\0';
    }
    if (owner != map->human) {
        int diff = word(PA_g_difficultyLevel, &ok), year = v->year;
        int rank = word(PA_g_civRank + 2u * (unsigned)map->human, &ok);
        mult = 16 - 2 * diff;
        if (year >= 0 && rank == 7 && diff > 1) mult -= 2;
        if (mult < 1) mult = 1;
    }
    if (v->production >= 0 && v->production < 28) cost = le16(map->unit_types + 22 * v->production + 12);
    else if (v->production < 0 && v->production >= -45)
        cost = word(PA_g_improvementTypes + 6u * (unsigned)-v->production, &ok);
    else return 0;
    if (cost < 0 || cost > 999 || mult > 80) return 0;
    v->box = cost * mult;
    for (i = 0; i < 24; i++)
        if (b & 1u << i) v->build[v->nbuild++] = (uint8_t)(i + 1);
    for (i = 1; i <= 21; i++)
        if (word(PA_g_wonderCities + 2u * (unsigned)i, &ok) == index) v->build[v->nbuild++] = (uint8_t)(24 + i);
    for (i = 0; i < 128 && v->nunits < PSNES_CITY_UNITS; i++) {
        const uint8_t *u = map->unit(map, owner, i);
        if (u[3] < 28u && u[11] == (unsigned)index) v->unit[v->nunits++] = u[3];
    }
    if (!city_page(v, map, rec, scratch, mult, &ok)) return 0;
    g.sold = (rec[6] & 128u) != 0u;
    g.human = map->human;
    return ok;
}

static int city_point(int px, int py, HostEvent *out, int max)
{
    int32_t ox = 0, oy = 0, sx, sy;
    W16qRgn visible;
    int i;
    if (max < 3 || px < 0 || py < 0 || w16q_wnd_client_vis(g.window, &ox, &oy, &visible) != 0) return 0;
    sx = ox + (8 * px + 4) / 5;
    sy = oy + (8 * py + 4) / 5;
    for (i = 0; i < visible.n; i++)
        if (sx >= visible.r[i].l && sx < visible.r[i].r && sy >= visible.r[i].t && sy < visible.r[i].b) break;
    if (i == visible.n) return 0;
    memset(out, 0, 3u * sizeof *out);
    out[0].type = HOST_EV_MOUSEMOVE;
    out[0].x = (int16_t)sx;
    out[0].y = (int16_t)sy;
    out[1] = out[0];
    out[1].type = HOST_EV_LBUTTONDOWN;
    out[1].buttons = 1;
    out[2] = out[0];
    out[2].type = HOST_EV_LBUTTONUP;
    return 3;
}

static int scroll_click(unsigned id, HostEvent *out, int max)
{
    uint16_t h;
    int n = 0;
    if (max < 3) return 0;
    for (h = w16q_wnd_first(g.window); h != 0u && n++ < 128; h = w16q_wnd_next(h)) {
        W16qWnd w;
        W16qRgn visible;
        W16Rect r;
        if (!w16q_wnd(h, &w) || w.id != id || !w.shown || !w.enabled || w16q_wnd_vis(h, &visible) != 0 || !visible.n)
            continue;
        r = visible.r[0];
        if (r.l >= r.r || r.t >= r.b) return 0;
        memset(out, 0, 3u * sizeof *out);
        out[0].type = HOST_EV_MOUSEMOVE;
        out[0].x = (int16_t)((r.l + r.r) / 2);
        out[0].y = (int16_t)((r.t + r.b) / 2);
        out[1] = out[0];
        out[1].type = HOST_EV_LBUTTONDOWN;
        out[1].buttons = 1;
        out[2] = out[0];
        out[2].type = HOST_EV_LBUTTONUP;
        return 3;
    }
    return 0;
}

/* the core's list row of improvement slot `slot` clicked, or the sale deferred until the core's list shows it */
static int sell(int slot, HostEvent *out, int max)
{
    int i;
    if (g.sold || !g.list_valid) return 0;
    for (i = 0; i < g.list_count; i++)
        if (g.list_slots[i] == slot) break;
    if (i >= g.list_count) return 0;
    g.q.building = slot + 1;            /* the question's name (record 22) */
    if (i < g.list_scroll || i >= g.list_scroll + 12) {
        g.sale_slot = slot;
        g.sale_window = g.window;
        g.sale_wait = 0;
        g.sale_expires = w16q_now_us() + SALE_US;
        return 0;
    }
    return city_point(260, (15 * (i - g.list_scroll) + 7) / 2, out, max);
}

/* ---- the core's buy and sell questions (record 22; pamiga_dialog.c's steps) ---------------------------------- */
static uint16_t control_of(uint16_t window, unsigned id)
{
    uint16_t h;
    int n = 0;
    for (h = w16q_wnd_first(window); h != 0u && n++ < 128; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}

/* the question's text at address (the core's MenuZ argument) read into the model */
static int question_text(uint32_t address)
{
    char raw[512];
    int ok = 1;
    uint32_t n;
    for (n = 0; n < sizeof raw - 1u; n++) {
        raw[n] = (char)w16q_rd8((vptr_t)((address & 0xFFFF0000u) | ((address + n) & 0xFFFFu)), &ok);
        if (!ok) return 0;
        if (raw[n] == '\0') break;
    }
    if (n == sizeof raw - 1u) return 0;
    return psnes_city_question_parse(g.q.kind, raw, &g.qm);
}

/* 1 while the question is the active window, read and polled by the core */
static int question_active(void)
{
    W16qWnd w;
    return g.q.kind != PSNES_CITY_Q_NONE && g.q.valid && g.q.ready && g.q.depth == g.q.owner &&
           g.q.menus == g.q.owner_menu && g.q.window != 0u && w16q_active() == g.q.window &&
           w16q_wnd(g.q.window, &w) && w.shown && w.enabled;
}

static void question_end(void)
{
    memset(&g.q, 0, sizeof g.q);
    g.q.row = -1;
    sync();
}

/* the core's choice row (0 No, 1 Yes; -1: its OK under a message), after delay */
static void question_queue(int row, uint64_t delay)
{
    uint64_t now = w16q_now_us();
    g.q.pending = 1;
    g.q.row = g.qm.q_options == 2 ? row : -1;
    g.q.stage = 0;
    g.q.due = now + delay;
    g.q.expires = now + SALE_US;
}

static void question_probe(const ObsProbe *p)
{
    if (p->id == OBS_P_ShowTextDialog) {
        if (p->phase == OBS_ENTER) {
            g.q.depth++;
            if (g.q.kind == PSNES_CITY_Q_NONE && g.nested == 0) {
                int kind = p->ra == 0x10305CD4u ? PSNES_CITY_Q_BUY : p->ra == 0x10306291u ? PSNES_CITY_Q_SELL : 0;
                if (kind != PSNES_CITY_Q_NONE) {
                    g.q.kind = kind;
                    g.q.owner = g.q.depth;
                    g.q.row = -1;
                    if (kind == PSNES_CITY_Q_BUY) g.q.building = 0;
                }
            }
        } else {
            OBS_AT_EXIT(OBS_P_ShowTextDialog);
            if (g.q.kind != PSNES_CITY_Q_NONE && g.q.depth == g.q.owner) {
                int depth = g.q.depth;
                question_end();
                g.q.depth = depth;
            }
            if (g.q.depth > 0) g.q.depth--;
        }
    }
    if (p->id == OBS_P_MenuZ) {
        if (p->phase == OBS_ENTER) {
            g.q.menus++;
            if (g.q.kind != PSNES_CITY_Q_NONE && g.q.depth == g.q.owner && !g.q.valid && p->ra == 0x12200130u) {
                int ok = 1;
                g.q.owner_menu = g.q.menus;
                g.q.window = (uint16_t)core_word(w16q_arg32(p, 0), &ok);
                g.q.valid = ok && g.q.window != 0u && question_text(w16q_arg32(p, 2));
                g.q.yes = 0;
                sync();
            }
        } else {
            OBS_AT_EXIT(OBS_P_MenuZ);
            if (g.q.owner_menu != 0 && g.q.menus == g.q.owner_menu) {
                g.q.ready = g.q.pending = 0;
                g.q.owner_menu = 0;
                sync();
            }
            if (g.q.menus > 0) g.q.menus--;
        }
    }
    if (g.q.valid && g.q.menus == g.q.owner_menu && p->id == OBS_P_IsKeyPending && p->phase == OBS_ENTER &&
        p->ra == 0x12200AA5u) {
        int ok = 1, i;
        g.q.core_sel = core_word(PA_g_menuSelection, &ok);
        g.q.polls++;
        for (i = 0; i < g.qm.q_options && ok; i++)
            if (control_of(g.q.window, 500u + (unsigned)i) == 0u) ok = 0;
        if (!ok) {
            g.q.ready = g.q.pending = 0;
        } else if (!g.q.ready) {
            g.q.ready = 1;
            sync();
        }
    }
}

/* the question's input: Left, Right, Up, Down or Tab move between "Yes" and "No", Enter or Space take the chosen
 * one, Y and N theirs, a click a button; Escape, Backspace and the right button (the edition's B) answer No; a
 * message without choices goes on at any key or click */
static int question_input(const HostEvent *e)
{
    int arg = -1, hit;
    if (g.q.pending) return 0;
    if (e->type == HOST_EV_KEYDOWN) {
        unsigned vk = e->vk & 255u;
        if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;
        if (vk == 0x25u || vk == 0x26u || vk == 0x27u || vk == 0x28u || vk == 0x09u) {
            g.q.yes = !g.q.yes;
            sync();
        } else if (vk == 0x0Du || vk == 0x20u) {
            question_queue(g.q.yes, 0u);
        } else if (vk == 'Y' || vk == 'N') {
            g.q.yes = vk == 'Y';
            sync();
            question_queue(g.q.yes, SALE_CLICK_US);
        } else if (vk == 0x1Bu || vk == 0x08u || g.qm.q_options == 0) {
            question_queue(0, 0u);
        }
        return 0;
    }
    if (e->type == HOST_EV_RBUTTONDOWN) {
        question_queue(0, 0u);
        return 0;
    }
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    hit = psnes_city_hit(&g.m, e->x, e->y, &arg);
    if (hit == PSNES_CITY_HIT_YES || hit == PSNES_CITY_HIT_NO) {
        g.q.yes = hit == PSNES_CITY_HIT_YES;
        sync();
        question_queue(g.q.yes, SALE_CLICK_US);
    } else if (g.qm.q_options == 0) {
        question_queue(0, 0u);
    }
    return 0;
}

/* the queued answer's next step: the core's choice clicked, then (its selection seen in the core's poll) its OK */
static int question_release(HostEvent *out, int max)
{
    int n;
    if (!question_active() || present_profile_visible() != PRESENT_PROFILE_SNES || psnes_view() != PSNES_VIEW_CITY ||
        w16q_now_us() >= g.q.expires) {
        g.q.pending = 0;
        return 0;
    }
    if (w16q_now_us() < g.q.due) return 0;
    if (g.q.row < 0) {
        g.q.pending = 0;
        return core_click(control_of(g.q.window, 101u), out, max);
    }
    if (g.q.stage == 0) {
        n = core_click(control_of(g.q.window, 500u + (unsigned)g.q.row), out, max);
        if (n != 0) {
            g.q.stage = 1;
            g.q.sent_poll = g.q.polls;
        }
        return n;
    }
    if (g.q.polls == g.q.sent_poll || g.q.core_sel != g.q.row) return 0;
    g.q.pending = 0;
    return core_click(control_of(g.q.window, 101u), out, max);
}
#endif

void psnes_city_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    if (g.active && g.opening && e->type == OBS_DLG_CREATE && e->u.create.tmpl == 148) g.window = e->hwnd;
    if (e->type == OBS_WND_DESTROY && e->hwnd != 0u && e->hwnd == g.window) {
        g.window = 0;
        g.ready = 0;
        g.sale_slot = -1;
    }
#else
    (void)e;
#endif
}

void psnes_city_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->id == OBS_P_ProcessCity) {
        if (p->phase == OBS_ENTER) {
            if (g.active) {
                g.nested++;
                g.ready = 0;
            } else if (w16q_arg16(p, 1) == 1) {
                int index = w16q_arg16(p, 0);
                psnes_city_reset();
                if (index >= 0 && index < 128) {
                    g.active = g.opening = 1;
                    g.index = index;
                }
            }
        } else if (g.active) {
            OBS_AT_EXIT(OBS_P_ProcessCity);
            if (g.nested) {
                g.nested--;
            } else {
                g.active = g.ready = 0;
                g.window = 0;
                g.sale_slot = -1;
                g.generation++;
            }
        }
    }
    if (!g.active) return;
    question_probe(p);
    if (p->id == OBS_P_NormalizeCityHappiness && p->phase == OBS_EXIT && w16q_arg16(p, 0) == g.index) {
        /* the stages by the caller (amiga-city-source-contract.md: base, luxuries, buildings, military, wonders) */
        static const uint32_t k_site[PSNES_CITY_STAGES] = {0x1030381Au, 0x1030386Eu, 0x10303AD6u, 0x10303DA3u,
                                                           0x10303EC0u};
        int i, ok = 1;
        OBS_AT_EXIT(OBS_P_NormalizeCityHappiness);
        for (i = 0; i < PSNES_CITY_STAGES; i++)
            if (p->ra == k_site[i]) {
                if (i == 0) g.stage_mask = 0;
                g.stage[i][0] = word(PA_g_cityHappyCount, &ok);
                g.stage[i][1] = word(PA_g_cityUnhappyCount, &ok);
                if (ok) g.stage_mask |= 1u << i;
            }
    }
    if (p->id == OBS_P_AddWorkedSquareYields) {   /* a worked square's yields for the draw (pamiga_city.c) */
        if (p->phase == OBS_ENTER) {
            int k = w16q_arg16(p, 1);
            g.capture = -1;
            if (w16q_arg16(p, 0) == g.index && w16q_arg16(p, 2) == 1 && k >= 0 && k < PSNES_CITY_SQUARES) {
                g.capture = k;
                g.yield_mask[k] = 0;
            }
        } else {
            OBS_AT_EXIT(OBS_P_AddWorkedSquareYields);
            g.capture = -1;
        }
    } else if (p->id == OBS_P_GetSquareYield && p->phase == OBS_EXIT && g.capture >= 0) {
        int t = w16q_arg16(p, 2), value = (int16_t)w16q_ret_ax();
        OBS_AT_EXIT(OBS_P_GetSquareYield);
        if (t >= 0 && t < 3 && value >= 0 && value <= 99) {
            g.yields[g.capture][t] = (int8_t)value;
            g.yield_mask[g.capture] |= (uint8_t)(1u << t);
        }
    }
    if (p->id == OBS_P_DrawCityImprovementList && p->phase == OBS_EXIT && w16q_arg16(p, 0) == g.index) {
        int i, ok = 1;
        uint32_t slots = w16q_arg32(p, 5);
        OBS_AT_EXIT(OBS_P_DrawCityImprovementList);
        g.list_scroll = word(w16q_arg32(p, 1), &ok);
        g.list_count = word(w16q_arg32(p, 3), &ok);
        g.list_valid = 0;
        if (g.list_count >= 0 && g.list_count <= PSNES_CITY_BUILDINGS && g.list_scroll >= 0 &&
            g.list_scroll <= g.list_count) {
            for (i = 0; i < g.list_count; i++)
                g.list_slots[i] = word((slots & 0xFFFF0000u) | ((slots + 2u * (unsigned)i) & 0xFFFFu), &ok);
            g.list_valid = ok;
        }
        g.list_generation++;
    } else if (p->id == OBS_P_GR_DialogOpen && p->phase == OBS_EXIT && p->ra == 0x103000F8u) {
        OBS_AT_EXIT(OBS_P_GR_DialogOpen);
        g.opening = 0;
    } else if (p->id == OBS_P_CopyPortToWindow && p->phase == OBS_EXIT && w16q_arg32(p, 0) == PA_g_cityScreenPort) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        /* the other copies repaint retained pixels after the scratch totals were restored: only this complete
         * draw has fresh totals (pamiga_city.c) */
        if (p->ra == 0x1030571Au && g.nested == 0) {
            g.ready = snapshot(&g.m, g.index);
            sync();
        }
    }
#else
    (void)p;
#endif
}

int psnes_city_ready(void)
{
#if CIV_OBSERVER
    W16qWnd w;
    return g.active && g.ready && g.window != 0u &&
           ((w16q_active() == g.window && w16q_wnd(g.window, &w) && w.shown && w.enabled) || question_active());
#else
    return 0;
#endif
}

#if CIV_OBSERVER
/* the core's key ch (a city not the human's: Escape) */
static int key(unsigned ch, HostEvent *out)
{
    if (g.m.owner != g.human) ch = 27u;
    memset(out, 0, sizeof *out);
    out[0].type = HOST_EV_CHAR;
    out[0].ch = (uint16_t)(0x8000u | ch);
    return 1;
}

static void scroll(int d)
{
    if (g.page == PSNES_CITY_PAGE_UNITS) g.utop += d;
    else if (g.page == PSNES_CITY_PAGE_PRODUCTION) g.top += d;
    sync();
}

/* the City Menu's entry i: a page (the happiness page with the core's info panel on its happiness, whose draw
 * computes the stages; the Armed Forces Display with the panel on the units present, whose clicks it takes), or
 * the core's key */
static int choose(int i, HostEvent *out)
{
    static const int k_page[5] = {PSNES_CITY_PAGE_CITY, PSNES_CITY_PAGE_PRODUCTION, PSNES_CITY_PAGE_UNITS, -1,
                                  PSNES_CITY_PAGE_HAPPY};
    g.menu_open = 0;
    if (i >= 0 && i < 5 && k_page[i] >= 0) g.page = k_page[i];
    sync();
    if (i == 2 && g.m.panel != 0) return key('i', out);
    if (i == 4 && g.m.panel != 1) return key('h', out);
    if (i == 3) return key('v', out);   /* View: the core's city view */
    if (i == 5) return key('r', out);   /* Rename: the core's */
    return 0;
}

/* the input while the City Menu is open: Up, Down and Enter or a click choose, Escape, the right button (the
 * edition's B) and Backspace go back to the map, a click outside closes the menu */
static int menu_input(const HostEvent *e, HostEvent *out)
{
    int arg = -1;
    if (e->type == HOST_EV_KEYDOWN) {
        unsigned vk = e->vk & 255u;
        if (vk == 0x26u || vk == 0x28u) {
            g.menu_sel = (g.menu_sel + (vk == 0x26u ? PSNES_CITY_MENU_ITEMS - 1 : 1)) % PSNES_CITY_MENU_ITEMS;
            sync();
            return 0;
        }
        if (vk == 0x0Du || vk == 0x20u) return choose(g.menu_sel, out);
        if (vk == 0x1Bu || vk == 0x08u) return key(27u, out);
        return 0;
    }
    if (e->type == HOST_EV_RBUTTONDOWN) return key(27u, out);
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    if (psnes_city_hit(&g.m, e->x, e->y, &arg) == PSNES_CITY_HIT_MENU) return choose(arg, out);
    g.menu_open = 0;
    sync();
    return 0;
}

static void open_menu(void)
{
    g.menu_open = 1;
    g.menu_sel = g.page == PSNES_CITY_PAGE_CITY ? 0 : g.page == PSNES_CITY_PAGE_UNITS ? 2 :
                 g.page == PSNES_CITY_PAGE_HAPPY ? 4 : 1;
    sync();
}

/* a click on the City Display's square k: the core's city map square (pamiga_city.c's point), not the centre */
static int square(int k, HostEvent *out, int max)
{
    int dx = g.m.dx[k], dy = g.m.dy[k];
    if ((dx == 0 && dy == 0) || g.m.sq[k].black) return 0;
    return city_point(140 + 15 * (dx + 2), 34 + 15 * (dy + 2), out, max);
}

/* a click on the Armed Forces Display's unit n: the core's unit in its info panel when the panel shows them */
static int present_unit(int n, HostEvent *out, int max)
{
    if (g.m.panel != 0 || n < 0 || n >= 18) return 0;
    return city_point(168 + 45 * (n % 6) / 2, 116 + 20 * (n / 6), out, max);
}
#endif

int psnes_city_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    static const char k_pass[] = "abchimrv#123456789eq";
    unsigned ch = 0u;
    int arg = -1;
    if (max < 1 || !psnes_city_ready() || g.sale_slot >= 0) return 0;
    if (question_active()) return question_input(e);
    if (g.menu_open) return menu_input(e, out);
    if (e->type == HOST_EV_KEYDOWN) {
        unsigned vk = e->vk & 255u;
        if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;
        if (vk == 0x26u || vk == 0x28u) {       /* Up, Down: the page's list */
            scroll(vk == 0x26u ? -1 : 1);
            return 0;
        }
        if (vk == 0x08u) {                      /* Backspace: the edition's B, its City Menu */
            open_menu();
            return 0;
        }
        ch = (e->ch & 0x8000u) != 0u ? e->ch & 255u : vk == 0x1Bu ? 27u : vk == 0x0Du ? 13u : 0u;
        if (ch == 0u) return 0;
        if (ch != 27u && ch != 13u && (ch > 127u || strchr(k_pass, (int)ch) == NULL)) ch = 27u;
        return key(ch, out);
    }
    if (e->type == HOST_EV_RBUTTONDOWN) {       /* the edition's B: its City Menu */
        open_menu();
        return 0;
    }
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    switch (psnes_city_hit(&g.m, e->x, e->y, &arg)) {
    case PSNES_CITY_HIT_CHANGE: return key('c', out);
    case PSNES_CITY_HIT_BUY: return key('b', out);
    case PSNES_CITY_HIT_UP: scroll(-1); return 0;
    case PSNES_CITY_HIT_DOWN: scroll(1); return 0;
    case PSNES_CITY_HIT_SELL: return g.m.owner == g.human ? sell(g.m.build[arg] - 1, out, max) : 0;
    case PSNES_CITY_HIT_SQUARE: return g.m.owner == g.human ? square(arg, out, max) : 0;
    case PSNES_CITY_HIT_UNIT: return g.m.owner == g.human ? present_unit(arg, out, max) : 0;
    case PSNES_CITY_HIT_CITIZEN: {
        int first = g.m.size - g.m.specialists;
        if (arg < first || arg - first >= 9) return 0;
        return key((unsigned)('1' + arg - first), out);
    }
    default: return 0;
    }
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}

int psnes_city_release(HostEvent *out, int max)
{
#if CIV_OBSERVER
    W16qWnd w;
    int i, n;
    if (g.q.pending) return question_release(out, max);
    if (g.sale_slot < 0) return 0;
    if (!g.active || !g.ready || g.nested || !g.list_valid || g.sale_window != g.window ||
        present_profile_visible() != PRESENT_PROFILE_SNES || psnes_view() != PSNES_VIEW_CITY ||
        w16q_active() != g.window || !w16q_wnd(g.window, &w) || !w.shown || !w.enabled ||
        w16q_now_us() >= g.sale_expires) {
        g.sale_slot = -1;
        return 0;
    }
    if (g.sale_wait && g.list_generation == g.sale_generation) return 0;
    for (i = 0; i < g.list_count; i++)
        if (g.list_slots[i] == g.sale_slot) break;
    if (i == g.list_count) {
        g.sale_slot = -1;
        return 0;
    }
    if (i < g.list_scroll || i >= g.list_scroll + 12) {
        n = scroll_click(i < g.list_scroll ? 151u : 152u, out, max);
        if (n) {
            g.sale_wait = 1;
            g.sale_generation = g.list_generation;
        }
        return n;
    }
    n = city_point(260, (15 * (i - g.list_scroll) + 7) / 2, out, max);
    if (n) g.sale_slot = -1;
    return n;
#else
    (void)out;
    (void)max;
    return 0;
#endif
}
