/*
 * psnes_production.c - the SNES graphics' build list: the observer bridge (psnes_production.h; docs/
 * snes-graphics-record.md 21).
 *
 * The core's items are read when its production list's modal loop starts (RunModalDialogLoop from 1170:1C27, as
 * pamiga_production.c): the signed codes of its table (BP-230: slot 0 the city's production, the row r's code slot
 * r + 1) and each row's label from its list (the turns and the attack/defence/moves the core computed).  The
 * page's choice is made in the core's list: the list focused, its selection moved with the core's own Up and Down
 * keys to the item, then the core's button clicked.  Nothing of the core is written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "input.h"
#include "pamiga_core.h"
#include "profile.h"
#include "psnes_production.h"
#include "psnes_profile.h"
#include "w16_obs.h"

#define EXPIRES_US 5000000u             /* a queued choice given up */
#define CLICK_US 200000u                /* a clicked line shown red before the core's button */

static struct {
    int depth, ready, civ, pending, action, stage;
    uint32_t table, generation, changes, sent_change;
    uint16_t window, list;
    uint64_t due, expires;
    PsnesBuildList l;
} g;

void psnes_production_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
    g.pending = -1;
}

const PsnesBuildList *psnes_production_list(void)
{
    return &g.l;
}

uint32_t psnes_production_generation(void)
{
    return g.generation;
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

/* the first line showing the chosen item */
static void show(void)
{
    if (g.l.sel < g.l.top) g.l.top = g.l.sel;
    if (g.l.sel >= g.l.top + PSNES_BUILD_LINES) g.l.top = g.l.sel - PSNES_BUILD_LINES + 1;
    g.generation++;
}

static int snapshot(void)
{
    int i, ok = 1, count;
    if (g.civ < 0 || g.civ > 7 || g.table == 0u || g.list == 0u) return 0;
    count = w16q_lb_count(g.list);
    if (count <= 0 || count > PSNES_BUILD_MAX) return 0;
    memset(&g.l, 0, sizeof g.l);
    for (i = 0; i < count; i++) {
        char raw[256];
        PsnesBuildItem *it = &g.l.item[i];
        int code = core_word((g.table & 0xFFFF0000u) | ((g.table + 2u * (unsigned)(i + 1)) & 0xFFFFu), &ok);
        int n = w16q_lb_item(g.list, i, raw, (int)sizeof raw);
        if (!ok || code < -45 || code > 27 || n < 0 || n >= (int)sizeof raw - 1) return 0;
        raw[n] = '\0';
        it->code = (int16_t)code;
        (void)psnes_build_parse(raw, it);
    }
    g.l.owner = g.civ;
    g.l.count = count;
    g.l.sel = 0;                        /* the edition opens on its first line, whatever the production (record 21) */
    show();
    return 1;
}

static int active(void)
{
    W16qWnd w;
    return g.ready && g.depth == 1 && w16q_active() == g.window && w16q_wnd(g.window, &w) && w.shown && w.enabled;
}

/* a click on window h (the list: on its first visible row, a real item; pamiga_production.c) */
static int click(uint16_t h, HostEvent *out, int max)
{
    W16qWnd w;
    W16qRgn vis;
    W16Rect r;
    int x, y;
    if (max < 3 || h == 0u || !w16q_wnd(h, &w) || !w.shown || !w.enabled || w16q_wnd_vis(h, &vis) != 0 || !vis.n)
        return 0;
    r = vis.r[0];
    if (r.l >= r.r || r.t >= r.b) return 0;
    x = (r.l + r.r) / 2;
    y = (r.t + r.b) / 2;
    if (h == g.list) {
        x = w.cr.l + 2;
        y = w.cr.t + 1;
        if (x < r.l || x >= r.r || y < r.t || y >= r.b) return 0;
    }
    return core_click_at(x, y, out);
}

/* the core's Up or Down (the extended keys' scan codes: without the flag, NumLock reads them as the keypad's 8, 2) */
static int key(unsigned vk, HostEvent *out, int max)
{
    if (max < 2) return 0;
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;
    out[0].vk = (uint16_t)vk;
    out[0].scan = (uint16_t)(vk == 0x26u ? 0x148u : 0x150u);
    out[1] = out[0];
    out[1].type = HOST_EV_KEYUP;
    return 2;
}

/* the core's button action (101 OK, 102 Cancel, 103 Help) for the chosen item, after delay */
static void queue(int action, uint64_t delay)
{
    uint64_t now = w16q_now_us();
    g.pending = g.l.sel;
    g.action = action;
    g.stage = 0;
    g.due = now + delay;
    g.expires = now + EXPIRES_US;
}

static void choose(int sel)
{
    if (sel < 0) sel = 0;
    if (sel >= g.l.count) sel = g.l.count - 1;
    g.l.sel = sel;
    show();
}
#endif

void psnes_production_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    if (e->type == OBS_WND_DESTROY && e->hwnd != 0u && (e->hwnd == g.window || e->hwnd == g.list)) {
        g.ready = 0;
        g.pending = -1;
        g.window = g.list = 0;
        g.generation++;
    }
    if (e->type == OBS_LB && e->hwnd != 0u && e->hwnd == g.list) g.changes++;
#else
    (void)e;
#endif
}

void psnes_production_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->id == OBS_P_ChooseCityProduction) {
        if (p->phase == OBS_ENTER) {
            if (++g.depth == 1) {
                g.civ = w16q_arg16(p, 0);
                g.table = (p->arg_base & 0xFFFF0000u) | ((p->arg_base - 236u) & 0xFFFFu);
                g.ready = 0;
                g.pending = -1;
                g.window = g.list = 0;
                g.generation++;
            }
        } else {
            OBS_AT_EXIT(OBS_P_ChooseCityProduction);
            if (g.depth == 1) {
                g.ready = 0;
                g.table = 0u;
                g.pending = -1;
                g.window = g.list = 0;
                g.generation++;
            }
            if (g.depth > 0) g.depth--;
        }
    }
    if (p->id == OBS_P_RunModalDialogLoop && p->ra == 0x11701C27u && g.depth == 1) {
        if (p->phase == OBS_ENTER) {
            int ok = 1;
            g.window = (uint16_t)core_word(w16q_arg32(p, 0), &ok);
            g.list = control(104u);
            g.pending = -1;
            g.ready = ok && snapshot();
            g.generation++;
        } else {
            OBS_AT_EXIT(OBS_P_RunModalDialogLoop);
            g.ready = 0;
            g.pending = -1;
            g.generation++;
        }
    }
#else
    (void)p;
#endif
}

int psnes_production_ready(void)
{
#if CIV_OBSERVER
    return active();
#else
    return 0;
#endif
}

int psnes_production_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    int arg = -1;
    (void)out;
    (void)max;
    if (!active() || g.pending >= 0) return 0;
    if (e->type == HOST_EV_KEYDOWN) {
        unsigned vk = e->vk & 255u;
        if (vk == 0x26u) choose(g.l.sel - 1);                           /* Up, Down */
        else if (vk == 0x28u) choose(g.l.sel + 1);
        else if (vk == 0x21u) choose(g.l.sel - PSNES_BUILD_LINES);      /* Page Up, Page Down */
        else if (vk == 0x22u) choose(g.l.sel + PSNES_BUILD_LINES);
        else if (vk == 0x24u) choose(0);                                /* Home, End */
        else if (vk == 0x23u) choose(g.l.count - 1);
        else if (vk == 0x0Du || vk == 0x20u) queue(101, 0u);
        else if (vk == 0x70u) queue(103, 0u);                           /* F1: the core's help */
        else if (vk == 0x1Bu || vk == 0x08u) queue(102, 0u);
        return 0;
    }
    if (e->type == HOST_EV_RBUTTONDOWN) {       /* the edition's B */
        queue(102, 0u);
        return 0;
    }
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    switch (psnes_build_hit(&g.l, e->x, e->y, &arg)) {
    case PSNES_BUILD_HIT_ITEM:
        choose(arg);
        queue(101, CLICK_US);
        break;
    case PSNES_BUILD_HIT_HELP:
        choose(arg);
        queue(103, CLICK_US);
        break;
    case PSNES_BUILD_HIT_UP:
        if (g.l.top > 0) g.l.top--;
        if (g.l.sel >= g.l.top + PSNES_BUILD_LINES) g.l.sel = g.l.top + PSNES_BUILD_LINES - 1;
        g.generation++;
        break;
    case PSNES_BUILD_HIT_DOWN:
        if (g.l.top + PSNES_BUILD_LINES < g.l.count) g.l.top++;
        if (g.l.sel < g.l.top) g.l.sel = g.l.top;
        g.generation++;
        break;
    default: break;                             /* "Advice": the core's list has no advice */
    }
    return 0;
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}

int psnes_production_release(HostEvent *out, int max)
{
#if CIV_OBSERVER
    uint64_t now = w16q_now_us();
    int n, sel;
    if (g.pending < 0) return 0;
    if (!active() || present_profile_visible() != PRESENT_PROFILE_SNES || psnes_view() != PSNES_VIEW_BUILD ||
        now >= g.expires) {
        g.pending = -1;
        return 0;
    }
    if (now < g.due) return 0;
    if (g.action == 102) {
        g.pending = -1;
        return click(control(102u), out, max);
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
        return click(control((unsigned)g.action), out, max);
    }
    n = key(sel > g.pending ? 0x26u : 0x28u, out, max);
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
