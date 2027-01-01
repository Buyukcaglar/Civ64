/*
 * psnes_info.c - the SNES graphics' World reports: the observer bridge (psnes_info.h; docs/snes-graphics-record.md 31).
 *
 * The bridge follows the core's World reports as pamiga_world.c does, by their draws' return addresses: a report's
 * entry starts it (the Score only when it is shown: its second argument), its lines and titles are the strings it
 * draws (Top Five's city lines with ProcessCity's counts at its return, the Score's spaceship and total lines, the
 * Demographics' labels, values and ranks, the Wonders' lines before their truncation with the icons drawn before
 * them, the historian's headings and ranked lines), the Score's points the core's own totals at the page's end.  The
 * page's copy of g_reportPort into the window (CloseReportScreen's, the Wonders' copy between their pages) completes
 * a page, WaitForKeyOrClick armed past its input flush the core's readiness for a key.  The World Map's squares are
 * the map snapshot's as the play frame's, its window opening on the main map's view (the edition's).  The Hall of
 * Fame is the core's records (g_hallOfFame) when its page is complete (its own port's copy, 1080:0555), its new
 * entry ShowHallOfFame's argument.  The
 * Demographics' pages, the historian's two pages, the Wonders' list and the World Map's window turn on the page; any
 * other key or click is the core's Escape.  The pages themselves are psnes_info_page.c.  Nothing of the core is
 * written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "input.h"
#include "map/pmap.h"
#include "pamiga_core.h"
#include "psnes_info.h"
#include "psnes_map.h"
#include "psnes_names.h"
#include "w16_obs.h"

static struct {
    int active, depth, ready, waiting, armed, sent, skip;
    int top, page;                      /* the page's state */
    int icon;                           /* Wonders: the icon drawn for the next line (0: none) */
    uint16_t window;
    uint32_t generation;
    PsnesInfoModel m;
} g;

void psnes_info_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
}

const PsnesInfoModel *psnes_info_model(void)
{
    return &g.m;
}

uint32_t psnes_info_generation(void)
{
    return g.generation;
}

#if CIV_OBSERVER
static int word(uint32_t at, int *ok)
{
    return (int16_t)w16q_rd16((vptr_t)at, ok);
}

/* a core string (NUL-ended in its segment) folded to 20h..7Eh into out: 1, or 0 when it cannot be read */
static int core_text(uint32_t at, char out[PSNES_INFO_TEXT])
{
    uint8_t raw[128];
    unsigned n;
    size_t len;
    int ok = 1;
    for (n = 0; n + 1u < sizeof raw; n++) {
        raw[n] = w16q_rd8((vptr_t)((at & 0xFFFF0000u) | ((at + n) & 0xFFFFu)), &ok);
        if (!ok || raw[n] == 0u) break;
    }
    if (!ok) return 0;
    len = psnes_fold(raw, n, (uint8_t *)out, PSNES_INFO_TEXT - 1u);
    out[len] = '\0';
    return 1;
}

static int kind(unsigned id)
{
    if (id == OBS_P_ShowTopFiveCities) return PSNES_INFO_TOP5;
    if (id == OBS_P_ShowCivilizationScore) return PSNES_INFO_SCORE;
    if (id == OBS_P_ShowDemographicsReport) return PSNES_INFO_DEMO;
    if (id == OBS_P_ShowWondersOfTheWorld) return PSNES_INFO_WONDERS;
    if (id == OBS_P_ShowHistorianReport) return PSNES_INFO_HISTORY;
    if (id == OBS_P_ShowWorldMap) return PSNES_INFO_WORLD;
    if (id == OBS_P_ShowHallOfFame) return PSNES_INFO_FAME;
    return 0;
}

static int text_probe(unsigned id)
{
    return id == OBS_P_DrawScreenText || id == OBS_P_DrawShadowedScreenText || id == OBS_P_DrawCenteredScreenText ||
           id == OBS_P_DrawCenteredShadowedScreenText;
}

/* Top Five: the city ProcessCity has just computed for the line drawn before it */
static void top_city(int index)
{
    uint8_t b[28], w[2 * 22];
    PsnesInfoCity *c;
    int ok = 1, k;
    if (g.m.ncities < 1 || g.m.ncities > PSNES_INFO_CITIES || index < 0 || index >= 128 ||
        w16q_read((vptr_t)(PA_g_cities + 28u * (unsigned)index), b, sizeof b) != sizeof b ||
        w16q_read((vptr_t)PA_g_wonderCities, w, sizeof w) != sizeof w || b[7] < 1u || b[7] > 127u)
        return;
    c = &g.m.city[g.m.ncities - 1];
    c->size = b[7];
    c->specialist_types = (uint16_t)(b[20] | b[21] << 8);
    c->happy = word(PA_g_cityHappyCount, &ok);
    c->unhappy = word(PA_g_cityUnhappyCount, &ok);
    c->specialists = word(PA_g_citySpecialistCount, &ok);
    if (!ok || c->happy < 0 || c->unhappy < 0 || c->specialists < 0 ||
        c->happy + c->unhappy + c->specialists > c->size)
        c->happy = c->unhappy = c->specialists = 0;
    c->nwonders = 0;
    for (k = 1; k <= 21; k++)
        if ((int16_t)(w[2 * k] | w[2 * k + 1] << 8) == index) c->wonder[c->nwonders++] = (uint8_t)k;
}

/* the Score: a city's citizens by kind (its pass's ProcessCity) */
static void score_city(int index)
{
    int ok = 1, size, happy, unhappy, special;
    if (index < 0 || index >= 128) return;
    size = w16q_rd8((vptr_t)(PA_g_cities + 28u * (unsigned)index + 7u), &ok);
    happy = word(PA_g_cityHappyCount, &ok);
    unhappy = word(PA_g_cityUnhappyCount, &ok);
    special = word(PA_g_citySpecialistCount, &ok);
    if (!ok || happy < 0 || unhappy < 0 || special < 0 || happy + unhappy + special > size) return;
    g.m.people[0] += happy;
    g.m.people[1] += size - happy - unhappy - special;
    g.m.people[2] += unhappy;
    g.m.people[3] += special;
}

/* the Score's points: the core's totals at the page's end */
static void score_points(void)
{
    int ok = 1, year = word(PA_g_gameYear, &ok), peace = word(PA_g_peaceTurns, &ok);
    g.m.citizens = word(PA_g_scoreCitizenPoints, &ok);
    g.m.wonders = word(PA_g_scoreWonderPoints, &ok);
    g.m.pollution = -10 * word(PA_g_pollutedTileCount, &ok);
    g.m.peace = year > 0 && peace != 0 ? (3 * peace < 0 ? 0 : 3 * peace > 100 ? 100 : 3 * peace) : 0;
    g.m.future = 5 * word(PA_g_futureTechCount, &ok);
    g.m.total = word(PA_g_civScoreTotal, &ok);
    if (!ok) g.skip = 1;
}

static void text_line(const ObsProbe *p)
{
    char s[PSNES_INFO_TEXT];
    uint32_t ra = p->ra;
    if (!core_text(w16q_arg32(p, 0), s)) return;
    switch (g.m.kind) {
    case PSNES_INFO_TOP5:
        if (ra == 0x10800BE2u && g.m.ncities < PSNES_INFO_CITIES) {
            memset(&g.m.city[g.m.ncities], 0, sizeof g.m.city[0]);
            memcpy(g.m.city[g.m.ncities++].line, s, sizeof s);
        }
        break;
    case PSNES_INFO_SCORE:
        if (ra == 0x104017E4u) {        /* "SpaceShip: (n[ possible])" */
            g.m.spaceship_shown = 1;
            g.m.spaceship = psnes_info_number(s);
            g.m.possible = strstr(s, " possible") != NULL;
        }
        if (ra == 0x10401A8Eu) g.m.bonus = strncmp(s, "Bonus", 5) == 0;
        if (ra == 0x104012DFu) g.skip = 1;      /* "SCORING COMPLETED": the core's own page */
        break;
    case PSNES_INFO_DEMO:
        if (ra == 0x118812A5u) memcpy(g.m.title, s, sizeof s);
        else if (p->id == OBS_P_DrawShadowedScreenText && w16q_arg16(p, 2) == 8) {
            if (g.m.ndemo < PSNES_INFO_DEMO_ROWS) {     /* a label: its row */
                memset(&g.m.value[g.m.ndemo], 0, sizeof g.m.value[0]);
                g.m.rank[g.m.ndemo++] = 0;
            }
        } else if (p->id == OBS_P_DrawScreenText && ra != 0x1188245Au && w16q_arg16(p, 2) == 0x68 && g.m.ndemo > 0) {
            (void)psnes_info_value(s, &g.m.value[g.m.ndemo - 1]);
        } else if (ra == 0x1188236Au && g.m.ndemo > 0) {
            g.m.rank[g.m.ndemo - 1] = psnes_info_number(s);
        }
        break;
    case PSNES_INFO_WONDERS:
        if (ra == 0x11880DA7u) memcpy(g.m.heading, s, sizeof s);       /* "None discovered yet!" */
        break;
    case PSNES_INFO_HISTORY:
        if (ra == 0x11880E58u) memcpy(g.m.title, s, sizeof s);
        if (ra == 0x11880EADu) memcpy(g.m.heading, s, sizeof s);
        if (ra == 0x118811EBu && g.m.nlines < PSNES_INFO_LINES) memcpy(g.m.line[g.m.nlines++], s, sizeof s);
        break;
    default: break;
    }
}

/* a Hall of Fame name (32 bytes, NUL-ended) folded to 20h..7Eh */
static void fame_name(const uint8_t *b, char out[PSNES_INFO_FAME_NAME])
{
    size_t n = 0, len;
    while (n + 1u < PSNES_INFO_FAME_NAME && b[n] != 0u) n++;
    len = psnes_fold(b, n, (uint8_t *)out, PSNES_INFO_FAME_NAME - 1u);
    out[len] = '\0';
}

/* the Hall of Fame: the core's five entries (g_hallOfFame, 4Eh bytes each: the score +0, the difficulty +2, the year
 * +6, the leader's name +0Eh, the civilization's plural +2Eh), all read or none (the core's own page then) */
static void fame_read(void)
{
    uint8_t b[PSNES_INFO_FAME_SHOWN * 0x4E];
    int i;
    g.m.nfame = 0;
    if (w16q_read((vptr_t)PA_g_hallOfFame, b, sizeof b) != sizeof b) {
        g.skip = 1;
        return;
    }
    for (i = 0; i < PSNES_INFO_FAME_SHOWN; i++) {
        const uint8_t *r = b + 0x4E * i;
        PsnesInfoFame *f = &g.m.fame[i];
        f->score = (int16_t)(uint16_t)(r[0] | r[1] << 8);
        f->difficulty = (int16_t)(uint16_t)(r[2] | r[3] << 8);
        f->year = (int16_t)(uint16_t)(r[6] | r[7] << 8);
        fame_name(r + 0x0E, f->leader);
        fame_name(r + 0x2E, f->civ);
    }
    g.m.nfame = PSNES_INFO_FAME_SHOWN;
}

/* the page's state into the model, a new generation */
static void sync(void)
{
    g.m.top = g.top;
    g.m.page = g.page;
    psnes_info_clamp(&g.m);
    g.top = g.m.top;
    g.page = g.m.page;
    g.generation++;
}

/* the World Map's window centred on the main map's view (the edition's), and that view */
static void world_view(void)
{
    const PmapView *v = pmap_view_current();
    int l = (v->xv >= 0 ? v->xv : v->xv - 31) / 32, t = (v->yv >= 0 ? v->yv : v->yv - 31) / 32;
    if (v->gen == 0u || v->cols <= 0 || v->rows <= 0) {
        memset(g.m.view, 0, sizeof g.m.view);
        g.m.wx = (PSNES_WORLD_W - PSNES_INFO_WCOLS) / 2;
        g.m.wy = (PSNES_WORLD_H - PSNES_INFO_WROWS) / 2;
        return;
    }
    g.m.view[0] = (l % PSNES_WORLD_W + PSNES_WORLD_W) % PSNES_WORLD_W;
    g.m.view[1] = t;
    g.m.view[2] = v->cols;
    g.m.view[3] = v->rows;
    g.m.wx = g.m.view[0] + v->cols / 2 - PSNES_INFO_WCOLS / 2;
    g.m.wy = t + v->rows / 2 - PSNES_INFO_WROWS / 2;
}

static void page_ready(void)
{
    if (g.m.kind == PSNES_INFO_SCORE) score_points();
    if (g.m.kind == PSNES_INFO_WORLD) world_view();
    if (g.m.kind == PSNES_INFO_FAME) fame_read();
    g.top = g.page = 0;
    g.ready = !g.skip;
    sync();
}
#endif

void psnes_info_event(const ObsEvent *e)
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

void psnes_info_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    int k = kind(p->id);
    if (k == PSNES_INFO_SCORE && w16q_arg16(p, 1) == 0) return;     /* the Score computed, not shown */
    if (k) {
        if (p->phase == OBS_ENTER) {
            if (g.active) {
                g.depth++;
                g.ready = 0;
            } else {
                psnes_info_reset();
                g.active = 1;
                g.m.kind = k;
                g.m.fame_new = k == PSNES_INFO_FAME ? (int16_t)w16q_arg16(p, 0) : -1;    /* -1 from the title */
            }
        } else {
            OBS_AT_EXIT(OBS_P_ShowTopFiveCities);
            OBS_AT_EXIT(OBS_P_ShowCivilizationScore);
            OBS_AT_EXIT(OBS_P_ShowDemographicsReport);
            OBS_AT_EXIT(OBS_P_ShowWondersOfTheWorld);
            OBS_AT_EXIT(OBS_P_ShowHistorianReport);
            OBS_AT_EXIT(OBS_P_ShowWorldMap);
            OBS_AT_EXIT(OBS_P_ShowHallOfFame);
            if (!g.active) return;
            if (g.depth) {
                g.depth--;
            } else {
                g.active = g.ready = 0;
                g.window = 0;
                g.generation++;
            }
        }
        return;
    }
    if (!g.active || g.depth) return;
    if (p->phase == OBS_ENTER && text_probe(p->id) &&
        ((p->ra >> 16) == 0x1040u || (p->ra >> 16) == 0x1080u || (p->ra >> 16) == 0x1188u))
        text_line(p);
    if (g.m.kind == PSNES_INFO_TOP5 && p->id == OBS_P_ProcessCity && p->phase == OBS_EXIT && p->ra == 0x10800BEDu) {
        OBS_AT_EXIT(OBS_P_ProcessCity);
        top_city(w16q_arg16(p, 0));
    }
    if (g.m.kind == PSNES_INFO_SCORE) {
        if (p->id == OBS_P_DrawReportHeader && p->phase == OBS_ENTER && p->ra == 0x10401AB1u)
            memset(g.m.people, 0, sizeof g.m.people);       /* a pass again with closer rows */
        if (p->id == OBS_P_ProcessCity && p->phase == OBS_EXIT && p->ra == 0x1040137Bu) {
            OBS_AT_EXIT(OBS_P_ProcessCity);
            score_city(w16q_arg16(p, 0));
        }
    }
    if (g.m.kind == PSNES_INFO_WONDERS && p->phase == OBS_ENTER) {
        if (p->id == OBS_P_FillRectLogical && p->ra == 0x11880C03u) {   /* the core's next page */
            g.m.nwonders = 0;
            g.icon = 0;
        }
        if (p->id == OBS_P_DrawImprovementIconLogical && p->ra == 0x11880D46u) g.icon = w16q_arg16(p, 0) - 24;
        if (p->id == OBS_P_TruncateStringToLogicalWidth && p->ra == 0x11880D57u &&
            g.m.nwonders < PSNES_INFO_NWONDERS && core_text(w16q_arg32(p, 0), g.m.wonder_line[g.m.nwonders])) {
            g.m.wonder[g.m.nwonders++] = (uint8_t)(g.icon >= 1 && g.icon <= 21 ? g.icon : 0);
            g.icon = 0;
        }
    }
    if (p->id == OBS_P_CopyPortToWindow && p->phase == OBS_EXIT &&
        (((p->ra == 0x101803BEu || p->ra == 0x11880BCDu) && w16q_arg32(p, 0) == PA_g_reportPort) ||
         (p->ra == 0x1080055Au && g.m.kind == PSNES_INFO_FAME))) {        /* the Hall of Fame's own port */
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        page_ready();
        g.sent = 0;
    }
    if (p->id == OBS_P_WaitForKeyOrClick && (p->ra == 0x101803C6u || p->ra == 0x11880BD5u || p->ra == 0x10800562u)) {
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

int psnes_info_ready(void)
{
#if CIV_OBSERVER
    W16qWnd w;
    return g.active && g.ready && !g.depth && g.window != 0u && w16q_active() == g.window &&
           w16q_wnd(g.window, &w) && w.shown && w.enabled;
#else
    return 0;
#endif
}

int psnes_info_active(void)
{
    return g.active && !g.depth;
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

/* the edition's A on the page: the historian's second page, else the core's next page or out (a key before the
 * core waits is dropped, as the core's flush would drop it) */
static int advance(HostEvent *out, int max)
{
    int n;
    if (g.m.kind == PSNES_INFO_HISTORY && g.page == 0) {
        g.page = 1;
        sync();
        return 0;
    }
    if (!g.armed || g.sent) return 0;
    n = escape(out, max);
    if (n) {
        g.sent = 1;
        g.armed = 0;
    }
    return n;
}

static void turn(int page)
{
    if (g.m.kind != PSNES_INFO_DEMO || g.page == page) return;
    g.page = page;
    sync();
}

static void scroll(int d)
{
    if (g.m.kind != PSNES_INFO_WONDERS) return;
    g.top += d;
    sync();
}

/* the World Map's window moved by (dx, dy) squares */
static void pan(int dx, int dy)
{
    g.m.wx += dx;
    g.m.wy += dy;
    sync();
}
#endif

int psnes_info_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    if (max < 2 || !psnes_info_ready()) return 0;
    if (e->type == HOST_EV_KEYDOWN) {
        unsigned vk = e->vk & 255u;
        if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u) return 0;
        if ((vk == 0x25u || vk == 0x27u) && g.m.kind == PSNES_INFO_DEMO) {     /* Left, Right: the pages */
            turn(vk == 0x27u);
            return 0;
        }
        if ((vk == 0x26u || vk == 0x28u || vk == 0x21u || vk == 0x22u) && g.m.kind == PSNES_INFO_WONDERS) {
            scroll((vk == 0x26u || vk == 0x21u ? -1 : 1) * (vk == 0x21u || vk == 0x22u ? PSNES_INFO_SHOWN : 1));
            return 0;
        }
        if (vk >= 0x25u && vk <= 0x28u && g.m.kind == PSNES_INFO_WORLD) {      /* the arrows: the window */
            pan(vk == 0x25u ? -PSNES_INFO_WSTEP : vk == 0x27u ? PSNES_INFO_WSTEP : 0,
                vk == 0x26u ? -PSNES_INFO_WSTEP : vk == 0x28u ? PSNES_INFO_WSTEP : 0);
            return 0;
        }
        return advance(out, max);
    }
    if (e->type == HOST_EV_RBUTTONDOWN) return advance(out, max);
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    if (g.m.kind == PSNES_INFO_WORLD) {
        switch (psnes_info_hit(&g.m, e->x, e->y)) {
        case PSNES_INFO_HIT_PREV: pan(-PSNES_INFO_WSTEP, 0); return 0;
        case PSNES_INFO_HIT_NEXT: pan(PSNES_INFO_WSTEP, 0); return 0;
        case PSNES_INFO_HIT_UP: pan(0, -PSNES_INFO_WSTEP); return 0;
        case PSNES_INFO_HIT_DOWN: pan(0, PSNES_INFO_WSTEP); return 0;
        case PSNES_INFO_HIT_PAGE: return advance(out, max);
        default: return 0;
        }
    }
    switch (psnes_info_hit(&g.m, e->x, e->y)) {
    case PSNES_INFO_HIT_PREV: turn(0); return 0;
    case PSNES_INFO_HIT_NEXT: turn(1); return 0;
    case PSNES_INFO_HIT_UP: scroll(-1); return 0;
    case PSNES_INFO_HIT_DOWN: scroll(1); return 0;
    case PSNES_INFO_HIT_PAGE: return advance(out, max);
    default: return 0;
    }
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}

void psnes_info_world(const struct PsnesMapArt *a, int civ, int unit)
{
#if CIV_OBSERVER
    const PmapSrc *s = pmap_src_current();
    int x, y, bx = -1, by = -1;
    if (g.m.kind != PSNES_INFO_WORLD || a == NULL || !a->world.ok) return;
    if (s->gen != 0u && civ >= 0 && civ <= 7 && unit >= 0 && unit < 128) {
        const uint8_t *r = s->unit(s, civ, unit);
        if (r[1] < PSNES_WORLD_W && r[2] < PSNES_WORLD_H) {
            bx = r[1];
            by = r[2];
        }
    }
    for (y = 0; y < PSNES_WORLD_H; y++)
        for (x = 0; x < PSNES_WORLD_W; x++) {
            PsnesSq q;
            psnes_map_sq(&q, s, x, y);
            g.m.sq[y][x] = !q.black && x == bx && y == by
                               ? (uint8_t)PSNES_WORLD_BLINK
                               : (uint8_t)psnes_world_entry(&a->world, q.black, q.city, q.owner,
                                                            q.black ? 0u : psnes_map_code(a, &q));
        }
#else
    (void)a;
    (void)civ;
    (void)unit;
#endif
}
