/*
 * psnes_report.c - the SNES graphics' advisor pages: the observer bridge (psnes_report.h; docs/snes-graphics-record.md
 * 27).
 *
 * The bridge follows the core's six advisors as pamiga_reports.c does: an advisor's entry starts the report, each
 * DrawReportHeader a page, ProcessCity's statistics run for the report (at its callers' returns) a city of the
 * page, the page's copy of g_reportPort into the window its completion, WaitForKeyOrClick (armed past its input
 * flush) or the Intelligence loop's copy the core's readiness for a key.  The rest of a page is read from the
 * core's tables at that copy; Trade's totals are the numbers of the core's own lines.  The page's lists scroll and
 * choose on the page; every other key or click is the core's Escape, and the core's extra wait after its
 * Intelligence loop gets a second one.  The pages themselves are psnes_report_page.c.  Nothing of the core is
 * written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "input.h"
#include "pamiga_core.h"
#include "profile.h"
#include "psnes_names.h"
#include "psnes_profile.h"
#include "psnes_report.h"
#include "w16_obs.h"

static struct {
    int active, depth, ready, waiting, armed, sent, closing, page, shown_page;
    int top, sel;                       /* the page's state */
    int dossier;                        /* ShowCivDossier's civ (the Intelligence page with it chosen), 0: none */
    uint16_t window;
    uint32_t generation;
    int page_first;                     /* the current page's first city */
    PsnesReportModel m;
} g;

void psnes_report_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
}

const PsnesReportModel *psnes_report_model(void)
{
    return &g.m;
}

uint32_t psnes_report_generation(void)
{
    return g.generation;
}

#if CIV_OBSERVER
static int word(uint32_t at, int *ok)
{
    return (int16_t)w16q_rd16((vptr_t)at, ok);
}

static int rd(uint32_t at, void *b, uint32_t n)
{
    return w16q_read((vptr_t)at, b, n) == n;
}

/* a core string (at most n - 1 bytes, NUL-ended) folded to 20h..7Eh into out */
static int core_string(uint32_t at, char out[PSNES_REPORT_NAME], uint32_t n)
{
    uint8_t raw[64];
    size_t len;
    if (n > sizeof raw || !rd(at, raw, n)) return 0;
    for (len = 0; len < n && raw[len] != 0u; len++) {}
    if (len == n) return 0;
    len = psnes_fold(raw, len, (uint8_t *)out, PSNES_REPORT_NAME - 1u);
    out[len] = '\0';
    return 1;
}

static int kind(unsigned id)
{
    if (id == OBS_P_ShowScienceReport) return PSNES_REPORT_SCIENCE;
    if (id == OBS_P_ShowMilitaryReport) return PSNES_REPORT_MILITARY;
    if (id == OBS_P_ShowTradeReport) return PSNES_REPORT_TRADE;
    if (id == OBS_P_ShowAttitudeAdvisor) return PSNES_REPORT_ATTITUDE;
    if (id == OBS_P_ShowCityStatus) return PSNES_REPORT_STATUS;
    if (id == OBS_P_ShowIntelligenceAdvisor || id == OBS_P_ShowCivDossier) return PSNES_REPORT_INTELLIGENCE;
    return 0;
}

/* the page copies (each advisor's continuation, CloseReportScreen's, the Intelligence loop's) and the waits */
static int copy_ra(uint32_t ra)
{
    return ra == 0x101803BEu || ra == 0x101809A2u || ra == 0x10180CFAu || ra == 0x10181E0Au || ra == 0x10182122u ||
           ra == 0x1018163Eu;
}

static int wait_ra(uint32_t ra)
{
    return ra == 0x101803C6u || ra == 0x101809AAu || ra == 0x10180D02u || ra == 0x10181E12u || ra == 0x1018212Au;
}

/* the city ProcessCity has just computed for the report (pamiga_reports.c's snapshot) */
static void city(int index)
{
    uint8_t b[28];
    PsnesReportCity *c;
    int ok = 1;
    if (g.m.ncities >= PSNES_REPORT_CITIES || index < 0 || index >= 128 ||
        !rd(PA_g_cities + 28u * (unsigned)index, b, sizeof b) || b[6] == 0xFFu || b[7] < 1u || b[7] > 127u)
        return;
    c = &g.m.city[g.m.ncities];
    memset(c, 0, sizeof *c);
    if (!core_string(PA_g_cityNames + 32u * b[22], c->name, 32u)) return;
    c->size = b[7];
    c->disorder = b[6] & 1;
    c->buildings = b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    c->specialist_types = (uint16_t)(b[20] | b[21] << 8);
    c->food = word(PA_g_cityYields, &ok);
    c->shields = word(PA_g_cityShieldTotal, &ok);
    c->trade = word(PA_g_cityTrade, &ok);
    c->happy = word(PA_g_cityHappyCount, &ok);
    c->unhappy = word(PA_g_cityUnhappyCount, &ok);
    c->specialists = word(PA_g_citySpecialistCount, &ok);
    c->luxury = word(PA_g_cityLuxury, &ok);
    c->tax = word(PA_g_cityTax, &ok);
    c->science = word(PA_g_cityScience, &ok);
    if (!ok || c->specialists < 0 || c->happy < 0 || c->unhappy < 0 ||
        c->specialists + c->happy + c->unhappy > c->size)
        return;
    g.m.ncities++;
}

/* Trade's totals from the core's lines ("Total Income: n$", "Total Cost: n$", "Discoveries: n turns") */
static void totals(uint32_t at)
{
    static const char *const k_line[3] = {"Total Income:", "Total Cost:", "Discoveries:"};
    uint8_t raw[64];
    int i, ok = 1;
    unsigned n;
    for (n = 0; n + 1u < sizeof raw; n++) {
        raw[n] = w16q_rd8((vptr_t)((at & 0xFFFF0000u) | ((at + n) & 0xFFFFu)), &ok);
        if (!ok || raw[n] == 0u) break;
    }
    raw[n] = 0u;
    for (i = 0; ok && i < 3; i++) {
        size_t len = strlen(k_line[i]);
        if (strncmp((const char *)raw, k_line[i], len) == 0) {
            long v = strtol((const char *)raw + len, NULL, 10);
            int *to = i == 0 ? &g.m.income : i == 1 ? &g.m.costs : &g.m.turns;
            *to = v < 0 ? 0 : v > 99999 ? 99999 : (int)v;
        }
    }
}

static int knows(int civ, int advance, int *ok)
{
    return (word(PA_g_civKnownAdvances + 10u * (unsigned)civ + 2u * (unsigned)(advance >> 4), ok) >>
            (advance & 15)) & 1;
}

static void military(int civ)
{
    int t, c, ok = 1;
    g.m.nunits = 0;
    for (t = 0; t < PSNES_REPORT_UNITS; t++) {
        PsnesReportUnit *u = &g.m.unit[g.m.nunits];
        int any = 0;
        uint32_t type = PA_g_unitTypes + 22u * (unsigned)t;
        u->type = t;
        u->active = word(PA_g_activeUnits + 56u * (unsigned)civ + 2u * (unsigned)t, &ok);
        u->production = word(PA_g_unitsInProduction + 56u * (unsigned)civ + 2u * (unsigned)t, &ok);
        u->lost = word(PA_g_unitsLost + 56u * (unsigned)civ + 2u * (unsigned)t, &ok);
        u->moves = word(type + 4u, &ok);
        u->attack = word(type + 8u, &ok);
        u->defense = word(type + 10u, &ok);
        for (c = 0; c < 8 && t < 27; c++) any |= word(PA_g_unitsLost + 56u * (unsigned)c + 2u * (unsigned)t, &ok) != 0;
        if (!ok) break;
        if (g.m.kind == PSNES_REPORT_LOSSES ? any : u->active > 0 || u->production > 0) g.m.nunits++;
    }
}

/* the civ's capital: its last city in use with a Palace (DrawCivDossier's search) */
static void capital(int civ, char out[PSNES_REPORT_NAME])
{
    static uint8_t cities[128 * 28];
    int i;
    out[0] = '\0';
    if (!rd(PA_g_cities, cities, sizeof cities)) return;
    for (i = 127; i >= 0; i--) {
        const uint8_t *b = cities + 28 * i;
        if (b[6] != 0xFFu && b[11] == civ && (b[0] & 1u)) {
            (void)core_string(PA_g_cityNames + 32u * b[22], out, 32u);
            return;
        }
    }
}

static void intelligence(int human)
{
    int c, j, ok = 1, alive = word(PA_g_aliveCivsMask, &ok);
    g.m.ncivs = 0;
    g.m.show_units = word(PA_g_difficultyLevel, &ok) <= 1;
    for (j = 0; j < 8 && ok; j++) {
        PsnesReportCiv *v = &g.m.civs[g.m.ncivs];
        int id;
        c = j == 0 ? human : j;         /* the human's line first, then the others alive (and the dossier's) */
        if ((j != 0 && c == human) || c < 1 || c > 7 || (!(alive & 1 << c) && c != g.dossier)) continue;
        memset(v, 0, sizeof *v);
        v->civ = c;
        v->embassy = c == human || c == g.dossier ||
                     (word(PA_g_diplomacyStatus + 16u * (unsigned)human + 2u * (unsigned)c, &ok) & 0x40);
        if (!core_string(PA_g_civAdjectives + 32u * (unsigned)c, v->adjective, 32u) ||
            !core_string(PA_g_leaderNames + 32u * (unsigned)c, v->leader, 32u))
            continue;
        v->government = word(PA_g_government + 2u * (unsigned)c, &ok);
        v->treasury = word(PA_g_treasury + 2u * (unsigned)c, &ok);
        v->units = word(PA_g_civUnitCount + 2u * (unsigned)c, &ok);
        id = word(PA_g_playerCivId + 2u * (unsigned)c, &ok);
        if (id >= 0 && id < 16) {
            v->traits[0] = word(PA_g_civAttributes + 10u * (unsigned)id, &ok);
            v->traits[1] = word(PA_g_civAttributes + 10u * (unsigned)id + 2u, &ok);
            v->traits[2] = word(PA_g_civAttributes + 10u * (unsigned)id + 4u, &ok);
        }
        capital(c, v->capital);
        if (ok) g.m.ncivs++;
    }
}

/* the Science Advisor's cost (ShowScienceReport's formula), the bulbs, the target and the advances known */
static void science(int civ)
{
    int ok = 1, a, techs = word(PA_g_civTechCount + 2u * (unsigned)civ, &ok);
    int mult = 2 * word(PA_g_difficultyLevel, &ok) + word(PA_g_researchCostLeaderBonus, &ok) + 6;
    if (11 - techs > mult) mult = 11 - techs;
    g.m.cost = (int16_t)(uint16_t)(mult * techs * (g.m.year < 0 ? 1 : 2));
    g.m.progress = word(PA_g_civResearchProgress + 2u * (unsigned)civ, &ok);
    g.m.target = word(PA_g_researchTarget, &ok);
    g.m.nadv = 0;
    for (a = 0; a < PSNES_REPORT_ADVANCES && ok; a++)
        if (knows(civ, a, &ok)) g.m.adv[g.m.nadv++] = (uint8_t)a;
    if (!ok) g.m.cost = 0;
}

/* Trade's maintenance: the cities with each improvement (building bits 1..23; Barracks at the report's rate) */
static void maintenance(int human)
{
    int bit, i, ok = 1;
    int barracks = word(PA_g_difficultyLevel, &ok) / 2 + knows(human, 0x22, &ok) + knows(human, 0x25, &ok);
    g.m.nmaint = 0;
    for (bit = 1; bit < 24 && ok; bit++) {
        int count = 0, upkeep = bit == 1 ? barracks : word(PA_g_improvementTypes + 6u * (unsigned)(bit + 1) + 2u, &ok);
        for (i = 0; i < g.m.ncities; i++) count += (g.m.city[i].buildings >> bit) & 1u;
        if (count > 0 && upkeep > 0 && g.m.nmaint < PSNES_REPORT_MAINT) {
            g.m.maint[g.m.nmaint].id = bit + 1;
            g.m.maint[g.m.nmaint].count = count;
            g.m.maint[g.m.nmaint].cost = count * upkeep;
            g.m.nmaint++;
        }
    }
}

static void attitude(void)
{
    int i;
    g.m.population = 0;
    g.m.happy = g.m.unhappy = g.m.content = 0;
    for (i = 0; i < g.m.ncities; i++) {
        const PsnesReportCity *c = &g.m.city[i];
        g.m.population += (long)c->size * (c->size + 1) / 2 * 10000L;
        g.m.happy += c->happy;
        g.m.unhappy += c->unhappy;
        g.m.content += c->size - c->happy - c->unhappy;
    }
}

/* the page's state into the model, a new generation */
static void sync(void)
{
    g.m.top = g.top;
    g.m.sel = g.sel;
    psnes_report_clamp(&g.m);
    g.top = g.m.top;
    g.sel = g.m.sel;
    g.generation++;
}

/* the page complete: the rest of the model from the core's tables */
static void page_ready(void)
{
    int i, ok = 1, human = word(PA_g_humanPlayer, &ok);
    g.m.year = word(PA_g_gameYear, &ok);
    if (!ok || human < 0 || human > 7) return;
    switch (g.m.kind) {
    case PSNES_REPORT_MILITARY:
    case PSNES_REPORT_LOSSES: military(g.m.civ); break;
    case PSNES_REPORT_INTELLIGENCE: intelligence(human); break;
    case PSNES_REPORT_SCIENCE: science(g.m.civ); break;
    case PSNES_REPORT_TRADE: maintenance(human); break;
    case PSNES_REPORT_ATTITUDE: attitude(); break;
    default: break;
    }
    if (g.shown_page != g.page) {       /* a new page: its first city on top */
        g.shown_page = g.page;
        if (g.m.kind == PSNES_REPORT_SCIENCE || g.m.kind == PSNES_REPORT_INTELLIGENCE) g.top = 0;
        else if (g.m.kind != PSNES_REPORT_TRADE || g.sel == 0) g.top = g.page_first;
        if (g.m.kind != PSNES_REPORT_TRADE) g.sel = 0;
        for (i = 0; g.dossier && i < g.m.ncivs; i++)
            if (g.m.civs[i].civ == g.dossier) g.sel = i;
    }
    g.ready = 1;
    sync();
}
#endif

void psnes_report_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    if (g.active && !g.depth && !g.window && e->type == OBS_DLG_CREATE && e->u.create.tmpl == 148)
        g.window = e->hwnd;
    if (e->type == OBS_WND_DESTROY && e->hwnd != 0u && e->hwnd == g.window) {
        g.window = 0;
        g.ready = 0;
    }
#else
    (void)e;
#endif
}

void psnes_report_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    int k = kind(p->id);
    if (k || p->id == OBS_P_ShowNestedCivDossier) {
        if (p->phase == OBS_ENTER) {
            if (g.active) {             /* the Intelligence's nested dossier: the core's own window */
                g.depth++;
                g.ready = 0;
            } else if (k) {
                int ok = 1;
                psnes_report_reset();
                g.active = 1;
                g.m.kind = k;
                g.m.civ = k == PSNES_REPORT_INTELLIGENCE ? word(PA_g_humanPlayer, &ok) : w16q_arg16(p, 0);
                if (p->id == OBS_P_ShowCivDossier) g.dossier = w16q_arg16(p, 0);
                if (g.dossier < 1 || g.dossier > 7) g.dossier = 0;
                g.m.income = g.m.costs = g.m.turns = -1;
                g.m.target = -1;
                g.shown_page = -1;
                if (!ok || g.m.civ < 0 || g.m.civ > 7) g.active = 0;
            }
        } else {
            OBS_AT_EXIT(OBS_P_ShowScienceReport);
            OBS_AT_EXIT(OBS_P_ShowMilitaryReport);
            OBS_AT_EXIT(OBS_P_ShowTradeReport);
            OBS_AT_EXIT(OBS_P_ShowAttitudeAdvisor);
            OBS_AT_EXIT(OBS_P_ShowCityStatus);
            OBS_AT_EXIT(OBS_P_ShowIntelligenceAdvisor);
            OBS_AT_EXIT(OBS_P_ShowCivDossier);
            OBS_AT_EXIT(OBS_P_ShowNestedCivDossier);
            if (!g.active) return;
            if (g.depth) {
                g.depth--;
            } else if (k) {
                g.active = g.ready = 0;
                g.window = 0;
                g.generation++;
            }
        }
        return;
    }
    if (!g.active || g.depth) return;
    if (p->id == OBS_P_DrawCasualtyReport && p->phase == OBS_ENTER) g.m.kind = PSNES_REPORT_LOSSES;
    if (p->id == OBS_P_DrawReportHeader && p->phase == OBS_ENTER) {
        g.page++;
        g.page_first = g.m.ncities;
        g.ready = 0;
    }
    if (p->id == OBS_P_ProcessCity && p->phase == OBS_EXIT &&
        (p->ra == 0x10180D25u || p->ra == 0x10181E35u || p->ra == 0x1018214Du)) {
        OBS_AT_EXIT(OBS_P_ProcessCity);
        city(w16q_arg16(p, 0));
    }
    if (g.m.kind == PSNES_REPORT_TRADE && p->phase == OBS_ENTER && (p->ra >> 16) == 0x1018u &&
        (p->id == OBS_P_DrawScreenText || p->id == OBS_P_DrawShadowedScreenText))
        totals(w16q_arg32(p, 0));
    if (p->id == OBS_P_CopyPortToWindow && p->phase == OBS_EXIT && copy_ra(p->ra) &&
        w16q_arg32(p, 0) == PA_g_reportPort) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        page_ready();
        g.sent = 0;
        if (g.m.kind == PSNES_REPORT_INTELLIGENCE && p->ra == 0x1018163Eu) g.armed = 1;
    }
    if (p->id == OBS_P_WaitForKeyOrClick && wait_ra(p->ra)) {
        if (p->phase == OBS_ENTER) {
            g.waiting = 1;
            g.armed = g.sent = 0;
        } else {
            OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);
            g.waiting = g.armed = 0;
        }
    }
    if (p->id == OBS_P_FlushInputEvents && p->phase == OBS_EXIT && p->ra == 0x10380C3Du && g.waiting) {
        OBS_AT_EXIT(OBS_P_FlushInputEvents);
        g.armed = 1;
    }
#else
    (void)p;
#endif
}

int psnes_report_ready(void)
{
#if CIV_OBSERVER
    W16qWnd w;
    return g.active && g.ready && !g.depth && g.window != 0u && w16q_active() == g.window &&
           w16q_wnd(g.window, &w) && w.shown && w.enabled;
#else
    return 0;
#endif
}

#if CIV_OBSERVER
/* the core's Escape (a key-down and its key-up) */
static int escape(HostEvent *out, int max)
{
    if (max < 2) return 0;
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;
    out[0].vk = 0x1Bu;
    out[0].scan = 1u;
    out[0].ch = (uint16_t)(0x8000u | 0x1Bu);
    out[1] = out[0];
    out[1].type = HOST_EV_KEYUP;
    out[1].ch = 0;
    return 2;
}

/* the edition's A on the page: the core's next page or out (a key before the core waits is dropped, as the core's
 * flush would drop it) */
static int advance(HostEvent *out, int max)
{
    int n;
    if (!g.armed || g.sent) return 0;
    n = escape(out, max);
    if (n) {
        g.sent = 1;
        g.armed = 0;
        if (g.m.kind == PSNES_REPORT_INTELLIGENCE && !g.waiting) g.closing = 1;
    }
    return n;
}

static void scroll(int d)
{
    if (g.m.kind == PSNES_REPORT_INTELLIGENCE) g.sel += d;
    else g.top += d;
    sync();
}
#endif

int psnes_report_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    int arg = -1;
    if (max < 2 || !psnes_report_ready()) return 0;
    if (e->type == HOST_EV_KEYDOWN) {
        unsigned vk = e->vk & 255u;
        if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;
        if (vk == 0x26u || vk == 0x28u) {       /* Up, Down: the list, Intelligence's civ */
            scroll(vk == 0x26u ? -1 : 1);
            return 0;
        }
        if (vk == 0x21u || vk == 0x22u) {       /* Page Up, Page Down: the list by its lines shown */
            if (g.m.kind != PSNES_REPORT_INTELLIGENCE) scroll((vk == 0x21u ? -1 : 1) * psnes_report_shown(&g.m));
            return 0;
        }
        if ((vk == 0x25u || vk == 0x27u) && g.m.kind == PSNES_REPORT_TRADE) {  /* Left, Right: Trade's tabs */
            g.sel = vk == 0x27u;
            g.top = 0;
            sync();
            return 0;
        }
        return advance(out, max);
    }
    if (e->type == HOST_EV_RBUTTONDOWN) return advance(out, max);
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    switch (psnes_report_hit(&g.m, e->x, e->y, &arg)) {
    case PSNES_REPORT_HIT_UP: scroll(-1); return 0;
    case PSNES_REPORT_HIT_DOWN: scroll(1); return 0;
    case PSNES_REPORT_HIT_LINE:
        g.sel = arg;
        sync();
        return 0;
    case PSNES_REPORT_HIT_TAB:
        if (g.sel != arg) {
            g.sel = arg;
            g.top = 0;
            sync();
        }
        return 0;
    case PSNES_REPORT_HIT_PAGE: return advance(out, max);
    default: return 0;
    }
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}

int psnes_report_release(HostEvent *out, int max)
{
#if CIV_OBSERVER
    int n;
    /* the core waits once more after leaving its Intelligence loop: the close already asked for answers it */
    if (!g.closing || g.m.kind != PSNES_REPORT_INTELLIGENCE || !g.waiting || !g.armed || g.sent) return 0;
    if (present_profile_visible() != PRESENT_PROFILE_SNES || psnes_view() != PSNES_VIEW_REPORT ||
        !psnes_report_ready()) {
        g.closing = 0;
        return 0;
    }
    n = escape(out, max);
    if (n) {
        g.sent = 1;
        g.armed = 0;
        g.closing = 0;
    }
    return n;
#else
    (void)out;
    (void)max;
    return 0;
#endif
}
