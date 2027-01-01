/*
 * pmst_view.c - the Modern startup screens' view, frame and input (MODERN-16; pmst.h).
 *
 * The core's place in its startup is PamigaFlow's (pamiga_flow.h: the intro, the title MenuZ 11E0:0729, the Birth,
 * the setup MenuZ 10E8:0528 with its items 500.. and OK 101 / Go Back 102, RunTextInputDialog's EDIT 450, the
 * briefing's dialog 151); the screens follow it as Civ1RE's flow went: Intro, title menu, Birth, Difficulty Level,
 * Level of Competition, Pick your tribe, Name of your Tribe (Custom), Your Name, briefing.  The Intro runs on its own
 * clock from the art's readiness, concurrently with the core's own intro (Civ1RE: every edition's intro from launch),
 * and ends at its menu after about 73 s or at any key or click (the global skip, which ends the core's intro too).
 *
 * The player's choices go to the core as its own dialogs take them (the SNES screens' pattern, psnes_profile.c): an
 * option is chosen with a click on the core's item, then OK once the core's MenuZ polled the new selection; Go Back
 * is a click on 102; the name pages' keys go to the core's EDIT as they are (it keeps the text, selection and caret;
 * printable keys past Civ1RE's 31 characters are held back here); the briefing's key or click is the core's.  The
 * displayed selection is this module's (it moves at once, the portrait with it) and takes the core's whenever the
 * core's changes.  Nothing is posted without the player's input.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dos/pdos_scn_fame.h"
#include "dos/pdos_scn_slots.h"
#include "input.h"
#include "modern/pmst.h"
#include "modern/pmst_int.h"
#include "observe.h"
#include "pamiga_core.h"
#include "pamiga_flow.h"
#include "pmod.h"
#include "present.h"
#include "slots.h"
#include "w16_obs.h"

/* MODERN-17: V_CUSTOM, V_FAME and V_SLOTS, the other title branches (and the play's Save and Load) */
enum { V_NONE = 0, V_BLACK, V_INTRO, V_MENU, V_BIRTH, V_PAGE, V_BRIEF, V_HOLD, V_CUSTOM, V_FAME, V_SLOTS };
#define HOLD_MS 3000u                   /* the last screen held across the core's short gaps (the title's return, the
                                           setup's end before the briefing) */
#define PENDING_MS 10000u               /* a queued choice expires */
#define DLG_CUSTOM 143u                 /* CustomizeWorldDialog's GR_DialogOpen(8Fh) (1108:028B) */
#define DLG_FAME 148u                   /* ShowHallOfFame's GR_DialogOpen(94h) (1080:012F) */
#define VA_WORLD 0x12D838F4u            /* g_worldParams: 4 x i16, each group's choice (pdos_scn_custom.c) */
#define CUSTOM_REGION 0x323u            /* dialog 143's Region of group q item i: 0x323 + 4q + i */
#define CUSTOM_OK 0x65u
#define CUSTOM_CANCEL 0x66u
#define DOUBLE_MS 500u                  /* a double click (GetDoubleClickTime's default) */

static struct {
    PamigaFlow flow;
    PresentFrame out;
    int out_ready;
    int view;                           /* the view drawn */
    int shown, switched, cursor_hidden;
    uint64_t now_ms;
    int intro_on, intro_skipped;
    uint64_t intro_origin;
    uint64_t birth_seen_us, birth_origin;
    uint32_t *transition;               /* the menu last shown: the Birth's first leg */
    int menu_sel, menu_sel_core;
    PmstPage page;
    int page_live, page_sel_core;
    uint32_t edit_sig;
    uint16_t brief_hwnd;
    uint32_t brief[1024];
    size_t brief_n;
    int brief_tribe;                    /* MODERN-17: the briefing frame's ruler (pmst_briefing_tribe) */
    uint64_t hold_until;
    PmstControls v;
    int dirty;
    uint32_t drawn_tick;
    uint64_t drawn_ms;                  /* the Birth's last drawn 60 Hz slot */
    unsigned drawn_blink;
    char diag[320];
    /* MODERN-17 */
    int custom_pending, fame_pending, slots_pending, slots_live;
    uint16_t custom_hwnd, fame_hwnd;
    PmstCustom custom;
    int custom_core[PMST_CUSTOM_GROUPS];
    PmstFameEntry fame[PMST_FAME_ENTRIES];
    int nfame;
    PmstSlots slots;
    char last_slot[13];                 /* the file last chosen on a slot page of this run (Save starts there) */
    int load_hold;                      /* MODERN-35: the load page kept through a load from the title (load_holding) */
    uint64_t load_t0;
} g;

#if CIV_OBSERVER
static uint8_t g_keys[256], g_pass[256];
static struct {
    int pending, choose, stage, kind, step;
    uint16_t dialog;
    uint32_t poll;
    uint64_t expires;
    int intro_sent, birth_sent;
    int birth_early;                    /* MODERN-18: a key or click in the Birth before its world was made */
    int mouse;                          /* a left press taken here: its moves and release too */
    int armed_option;                   /* the option pressed on, -1 */
    uint64_t last_click;
    int last_option;
} g_in;
#endif

static int visible(void)
{
    return present_modern_active() && present_profile_visible() == PRESENT_PROFILE_WINDOWS;
}

void pmst_reset(void)
{
    if (g.out_ready) {
        present_frame_free(&g.out);
    }
    if (g.transition != NULL) {
        host_free(g.transition);
    }
    memset(&g, 0, sizeof g);
    pamiga_flow_reset(&g.flow);
    g.menu_sel_core = g.page_sel_core = -1;
    g.v.mx = g.v.my = -1;
    g.v.pressed_option = -1;
    g.v.focused = 1;
    g.custom_core[0] = g.custom_core[1] = g.custom_core[2] = g.custom_core[3] = -1;
    g.slots.armed_row = g.slots.last_row = -1;
    pmst_art_free();
#if CIV_OBSERVER
    memset(g_keys, 0, sizeof g_keys);
    memset(g_pass, 0, sizeof g_pass);
    memset(&g_in, 0, sizeof g_in);
    g_in.pending = g_in.armed_option = g_in.last_option = -1;
#endif
}

/* ---- the observer ---------------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
/* the briefing's text (the core builds it into g_messageText before GR_DialogOpen(151), 10E8:10B9): Windows-1252, its
 * line breaks within a paragraph one blank (the page wraps it), an empty line or '^' a break, runs of blanks one */
static void read_briefing(uint16_t hwnd)
{
    static char raw[1024];
    uint32_t n = w16q_strn((vptr_t)PA_g_messageText, raw, sizeof raw), i;
    int ok = 1, human, alt;
    size_t k = 0;
    g.brief_hwnd = hwnd;
    if (n >= sizeof raw) {
        n = 0u;
    }
    for (i = 0; i < n && k < 1023u; i++) {
        uint8_t c = (uint8_t)raw[i];
        uint32_t cp;
        if (c == '\r') {
            continue;
        }
        if (c == '^' || (c == '\n' && i + 1u < n && (raw[i + 1u] == '\n' || raw[i + 1u] == '\r'))) {
            if (k > 0u && g.brief[k - 1u] == ' ') {
                k--;
            }
            if (k == 0u || g.brief[k - 1u] != '\n') {
                g.brief[k++] = '\n';
            }
            continue;
        }
        if (c == '\n' || c == '\t') {
            c = ' ';
        }
        if (c == ' ' && (k == 0u || g.brief[k - 1u] == ' ' || g.brief[k - 1u] == '\n')) {
            continue;
        }
        (void)pmst_cp1252(&c, 1u, &cp, 1u);
        g.brief[k++] = cp;
    }
    while (k > 0u && (g.brief[k - 1u] == ' ' || g.brief[k - 1u] == '\n')) {
        k--;
    }
    g.brief_n = k;
    human = core_word(PA_g_humanPlayer, &ok);
    alt = core_word(PA_g_altCivSetMask, &ok);
    g.brief_tribe = pmst_briefing_tribe(ok ? human : -1, ok ? alt : 0, g.flow.custom, g.flow.setup.tribe);
    g.dirty = 1;
}
#endif

#if CIV_OBSERVER
/* MODERN-17: the Hall of Fame's entries (g_hallOfFame, pdos_scn_fame.h: score +0, difficulty +2, year +6, population
 * +0Ch, the leader +0Eh and the civilization's plural +2Eh), Windows-1252 */
static void read_fame(void)
{
    uint8_t rec[PDOS_FAME_ENTRIES * PDOS_FAME_REC];
    int i;
    g.nfame = 0;
    if (w16q_read((vptr_t)PDOS_FAME_VA, rec, (uint32_t)sizeof rec) != (uint32_t)sizeof rec) {
        return;
    }
    for (i = 0; i < PDOS_FAME_ENTRIES && i < PMST_FAME_ENTRIES; i++) {
        const uint8_t *r = rec + (size_t)i * PDOS_FAME_REC;
        PmstFameEntry *e = &g.fame[g.nfame];
        size_t n;
        memset(e, 0, sizeof *e);
        e->score = (int16_t)(uint16_t)(r[0] | r[1] << 8);
        e->difficulty = (int16_t)(uint16_t)(r[2] | r[3] << 8);
        e->year = (int16_t)(uint16_t)(r[6] | r[7] << 8);
        e->population = (int16_t)(uint16_t)(r[12] | r[13] << 8);
        for (n = 0; n < 32u && r[0x0E + n] != 0u; n++) {
        }
        e->nleader = pmst_cp1252(r + 0x0E, n, e->leader, 32u);
        for (n = 0; n < 32u && r[0x2E + n] != 0u; n++) {
        }
        e->nciv = pmst_cp1252(r + 0x2E, n, e->civ, 32u);
        g.nfame++;
    }
    g.dirty = 1;
}
#endif

void pmst_on_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    pamiga_flow_event(&g.flow, e);
    if (e->type == OBS_DLG_CREATE) {
        g.load_hold = 0;                /* MODERN-35: a dialog of the core's during the load (its own frame shows) */
    }
    if (e->type == OBS_DLG_CREATE && e->u.create.tmpl == 151u) {
        read_briefing(e->hwnd);
    } else if (e->type == OBS_DLG_CREATE && e->u.create.tmpl == DLG_CUSTOM && g.custom_pending) {
        g.custom_hwnd = e->hwnd;        /* MODERN-17: Customize World */
        g.custom.focus = 0;
        g.custom_core[0] = g.custom_core[1] = g.custom_core[2] = g.custom_core[3] = -1;
        g.dirty = 1;
    } else if (e->type == OBS_DLG_CREATE && e->u.create.tmpl == DLG_FAME && g.fame_pending) {
        g.fame_hwnd = e->hwnd;          /* MODERN-17: the Hall of Fame */
        read_fame();
    } else if (e->type == OBS_WND_DESTROY && e->hwnd != 0u) {
        if (e->hwnd == g.custom_hwnd) g.custom_hwnd = 0u;
        if (e->hwnd == g.fame_hwnd) g.fame_hwnd = 0u;
    }
#else
    (void)e;
#endif
}

void pmst_on_probe(const ObsProbe *p)
{
    pamiga_flow_probe(&g.flow, p);
#if CIV_OBSERVER
    /* MODERN-17: the title's other branches (their call sites, pamiga_flow.c) and the two game choosers */
    if (p->id == OBS_P_CustomizeWorldDialog && p->ra == 0x11e00826u) {
        g.custom_pending = p->phase == OBS_ENTER;
        if (p->phase != OBS_ENTER) g.custom_hwnd = 0u;
    } else if (p->id == OBS_P_ShowHallOfFame && p->ra == 0x11e00847u) {
        g.fame_pending = p->phase == OBS_ENTER;
        if (p->phase != OBS_ENTER) g.fame_hwnd = 0u;
    } else if ((p->id == OBS_P_LoadGameFromFileDialog && p->ra == PDOS_SLOTS_RA_LOAD) ||
               (p->id == OBS_P_ShowSaveFileDialog && p->ra == PDOS_SLOTS_RA_SAVE)) {
        g.slots_pending = p->phase == OBS_ENTER ? (p->id == OBS_P_ShowSaveFileDialog ? 2 : 1) : 0;
        if (p->phase != OBS_ENTER) g.slots_live = 0;
    }
#endif
}

/* ---- the view -------------------------------------------------------------------------------------------------- */
static int intro_over(void)
{
    return g.intro_skipped || (g.now_ms - g.intro_origin) * 60u / 1000u >= PMST_MENU;
}

/* MODERN-35: the load page's last picture kept from its OK through the core's load until the game's windows are made
 * (present_game_made; the layout hold then keeps that picture until the game's frame follows the window, present.c),
 * so that the load cover and the game's framed layout never show between; a dialog of the core (pmst_on_event), its
 * menu, a return to the title or HOLD_MS end it earlier (the core's own frame then). Host clock only */
static int load_holding(void)
{
    const PamigaFlow *f = &g.flow;
    if (!g.load_hold) {
        return 0;
    }
    if (present_game_made() != 0 || g.now_ms - g.load_t0 >= HOLD_MS || f->scene == PAMIGA_CORE_TITLE ||
        (f->menu_active && f->menu_kind == PAMIGA_MENU_OTHER)) {
        g.load_hold = 0;
        return 0;
    }
    return 1;
}

static int startup_scene(void)
{
    int s = g.flow.scene;
    return s == PAMIGA_CORE_BOOT || s == PAMIGA_CORE_INTRO || s == PAMIGA_CORE_TITLE || s == PAMIGA_CORE_BIRTH ||
           s == PAMIGA_CORE_SETUP || s == PAMIGA_CORE_BRIEFING || (s == PAMIGA_CORE_PLAY && g.now_ms < g.hold_until);
}

static int next_view(void)
{
    const PamigaFlow *f = &g.flow;
    int held = g.view != V_NONE ? V_HOLD : V_NONE;
    if (pmst_art.ready != 1) {
        return pmst_art.ready == 0 && startup_scene() &&
                       (f->scene == PAMIGA_CORE_BOOT || f->scene == PAMIGA_CORE_INTRO || f->scene == PAMIGA_CORE_TITLE) ?
                   V_BLACK :
                   V_NONE;
    }
    switch (f->scene) {
    case PAMIGA_CORE_BOOT:
    case PAMIGA_CORE_INTRO:
    case PAMIGA_CORE_TITLE:
        if (f->menu_active && f->menu_kind == PAMIGA_MENU_OTHER) {
            return V_NONE;
        }
        return intro_over() ? V_MENU : V_INTRO;
    case PAMIGA_CORE_BIRTH:
        return V_BIRTH;
    case PAMIGA_CORE_SETUP:
        if (f->text_active && f->text_ready && f->edit_window != 0u) {
            return V_PAGE;
        }
        if (f->menu_active && f->menu_ready && f->menu_kind == PAMIGA_MENU_SETUP) {
            return V_PAGE;
        }
        if (f->menu_active && f->menu_kind == PAMIGA_MENU_OTHER) {
            return V_NONE;
        }
        return held;                    /* between the pages the last one stays */
    case PAMIGA_CORE_BRIEFING:
        return f->brief_window != 0u && f->brief_window == g.brief_hwnd ? V_BRIEF : held;
    case PAMIGA_CORE_PLAY:
        if (g.slots_live) {
            return V_SLOTS;             /* MODERN-17: the play's Save and Load */
        }
        if (load_holding()) {
            return held;                /* MODERN-35 */
        }
        return g.now_ms < g.hold_until ? held : V_NONE;
    case PAMIGA_CORE_BRANCH:
        /* MODERN-17: Load a Saved Game, Customize World, View Hall of Fame; between them the menu held */
        if (g.slots_live) return V_SLOTS;
        if (g.custom_hwnd != 0u) return V_CUSTOM;
        if (g.fame_hwnd != 0u) return V_FAME;
        if (f->menu_active && f->menu_kind == PAMIGA_MENU_OTHER) return V_NONE;
        if (load_holding()) return held;   /* MODERN-35 */
        return g.now_ms < g.hold_until ? held : V_NONE;
    default:
        return V_NONE;
    }
}

#if CIV_OBSERVER
/* the page shown: the step, its options, the displayed selection (the core's whenever the core's changes) */
static void page_update(void)
{
    const PamigaFlow *f = &g.flow;
    PmstPage *p = &g.page;
    int step = f->setup.step, core;
    if (f->text_active && f->text_ready && f->edit_window != 0u) {
        W16qEdit e;
        if (step != PMST_PAGE_TRIBE_NAME && step != PMST_PAGE_LEADER_NAME) {
            step = PMST_PAGE_LEADER_NAME;
        }
        if (p->page != step || !g.page_live) {
            g.dirty = 1;
        }
        p->page = step;
        p->count = 0;
        if (w16q_edit(f->edit_window, &e)) {
            size_t len = e.len < sizeof e.text ? e.len : sizeof e.text - 1u;
            uint32_t sig = 2166136261u;
            size_t i;
            for (i = 0; i < len; i++) {
                sig = (sig ^ (uint8_t)e.text[i]) * 16777619u;
            }
            sig = (sig ^ e.anchor) * 16777619u;
            sig = (sig ^ e.caret) * 16777619u;
            sig = (sig ^ e.focus) * 16777619u;
            p->name_n = pmst_cp1252((const uint8_t *)e.text, len, p->name, 255u);
            p->sel_a = e.anchor < p->name_n ? e.anchor : p->name_n;
            p->sel_b = e.caret < p->name_n ? e.caret : p->name_n;
            p->caret = p->sel_b;
            p->caret_on = e.focus;
            if (sig != g.edit_sig || !g.page_live) {
                g.edit_sig = sig;
                g.dirty = 1;
            }
        }
        p->caret_ms = g.now_ms;         /* Civ1RE: the blink runs from the animation's start, not the edit */
    } else {
        if (step < PMST_PAGE_DIFFICULTY || step > PMST_PAGE_TRIBE) {
            step = PMST_PAGE_DIFFICULTY;
        }
        if (p->page != step || !g.page_live) {
            p->page = step;
            p->selected = 0;
            g.page_sel_core = -1;
            g.dirty = 1;
        }
        p->count = pmst_option_count(step, f->setup.competition);
        if (f->menu_items > 0 && f->menu_items < p->count) {
            p->count = f->menu_items;
        }
        core = f->menu_selection;
        if (core >= 0 && core != g.page_sel_core) {
            g.page_sel_core = core;
            if (core < p->count) {
                p->selected = core;
                g.dirty = 1;
            }
        }
        if (p->selected >= p->count) {
            p->selected = p->count > 0 ? p->count - 1 : 0;
        }
    }
    p->competition = f->setup.competition;
    p->difficulty = f->setup.difficulty >= 0 ? f->setup.difficulty : 0;
    p->tribe = f->setup.tribe;
    p->custom = f->custom;
    g.page_live = 1;
}
#endif

static void out_init(void)
{
    if (!g.out_ready) {
        present_frame_init(&g.out, PMST_W, PMST_H);
        g.out_ready = 1;
    }
}

static void damage_all(void)
{
    g.out.damage.l = 0;
    g.out.damage.t = 0;
    g.out.damage.r = PMST_W;
    g.out.damage.b = PMST_H;
}

static void render(int view)
{
    int entered = view != g.view;
    PmstControls vv = g.v;
    if (!vv.focused) {
        vv.mx = vv.my = -1;             /* no hover without the keyboard (Civ1RE: the pointer -1, -1 unfocused) */
    }
    out_init();
    if (entered && g.view == V_MENU && view != V_MENU) {
        /* the menu last shown, for the Birth's first leg (civ_modern_presentation_remember_menu) */
        if (g.transition == NULL) {
            g.transition = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
        }
        memcpy(g.transition, g.out.px, PMST_PIXELS * sizeof(uint32_t));
    }
    switch (view) {
    case V_BLACK:
        if (entered) {
            memset(g.out.px, 0, PMST_PIXELS * sizeof(uint32_t));
            damage_all();
        }
        break;
    case V_INTRO: {
        PmstIntro a;
        pmst_intro_at(g.now_ms - g.intro_origin, g.intro_skipped, &a);
        /* MODERN-18: a slot's frame only when the presentation will show it (present_show_due: under the host clock
         * the budget drops frames; always under the virtual clock) */
        if (entered || (a.tick != g.drawn_tick && present_show_due())) {
            pmst_draw_intro(g.out.px, &a);
            g.drawn_tick = a.tick;
            damage_all();
        }
        break;
    }
    case V_MENU: {
        const PamigaFlow *f = &g.flow;
        /* the menu's selection is its own (Civ1RE's); it follows the core's only when the core's changes while its
         * menu is up (a queued choice), never at the core's menu's first poll: the Modern menu shows before it (the
         * core's intro still runs) and a selection moved meanwhile is kept */
        if (f->menu_kind != PAMIGA_MENU_TITLE || !f->menu_ready || f->menu_selection < 0) {
            g.menu_sel_core = -1;
        } else if (g.menu_sel_core < 0) {
            g.menu_sel_core = f->menu_selection;
        } else if (f->menu_selection != g.menu_sel_core) {
            g.menu_sel_core = f->menu_selection;
            if (f->menu_selection < PMST_MENU_ITEMS) {
                g.menu_sel = f->menu_selection;
            }
            g.dirty = 1;
        }
        if (entered || g.dirty) {
            pmst_draw_menu(g.out.px, g.menu_sel, &vv);
            damage_all();
        }
        break;
    }
    case V_BIRTH: {
        uint64_t ms;
        if (g.transition == NULL) {
            /* no menu was shown: the first leg from the default menu, row 0 selected (Civ1RE menu_default) */
            g.transition = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
            pmst_draw_menu(g.transition, 0, NULL);
        }
        if (g.flow.birth_start_us != g.birth_seen_us || entered) {
            if (g.flow.birth_start_us != g.birth_seen_us) {
                g.birth_origin = g.now_ms;
            }
            g.birth_seen_us = g.flow.birth_start_us;
        }
        ms = g.now_ms - g.birth_origin;
        /* MODERN-17: drawn on Civ1RE's 60 Hz slots, as the Intro is (a.tick), not at every millisecond: the core
         * polls the clock far more often while it makes the world (BeginWorldCreation runs under the Birth), and a
         * whole frame at each poll left it almost no time (Play on EARTH's world took about 29 s instead of 0.4 s) */
        if (entered || (ms * 60u / 1000u != g.drawn_ms && present_show_due())) {   /* MODERN-18 */
            g.drawn_ms = ms * 60u / 1000u;
            pmst_draw_birth(g.out.px, g.drawn_ms * 1000u / 60u, g.transition);
            damage_all();
        }
        break;
    }
    case V_PAGE: {
        unsigned blink;
#if CIV_OBSERVER
        page_update();
#endif
        blink = (unsigned)((g.page.caret_ms / 530u) % 2u);
        if (entered || g.dirty || ((g.page.page == PMST_PAGE_TRIBE_NAME || g.page.page == PMST_PAGE_LEADER_NAME) &&
                                   blink != g.drawn_blink)) {
            pmst_draw_page(g.out.px, &g.page, &vv);
            g.drawn_blink = blink;
            damage_all();
        }
        break;
    }
    case V_BRIEF:
        if (entered || g.dirty) {
            pmst_draw_briefing(g.out.px, g.brief_tribe, g.brief, g.brief_n);
            damage_all();
        }
        break;
#if CIV_OBSERVER
    case V_CUSTOM: {
        /* the core's choices (g_worldParams); the shown one takes the core's whenever the core's changes */
        int q;
        for (q = 0; q < PMST_CUSTOM_GROUPS; q++) {
            int ok = 1, c = (int16_t)w16q_rd16((vptr_t)(VA_WORLD + 2u * (uint32_t)q), &ok);
            if (ok && c >= 0 && c < PMST_CUSTOM_ITEMS && c != g.custom_core[q]) {
                g.custom_core[q] = c;
                g.custom.sel[q] = c;
                g.dirty = 1;
            }
        }
        if (entered || g.dirty) {
            pmst_draw_custom(g.out.px, &g.custom, &vv);
            damage_all();
        }
        break;
    }
#endif
    case V_FAME:
        if (entered || g.dirty) {
            pmst_draw_fame(g.out.px, g.fame, g.nfame);
            damage_all();
        }
        break;
    case V_SLOTS:
        if (entered || g.dirty) {
            pmst_draw_slots(g.out.px, &g.slots, g.v.focused);
            damage_all();
        }
        break;
    default:
        break;
    }
    if (view != V_PAGE) {
        g.page_live = 0;
    }
    g.dirty = 0;
    g.view = view;
}

void pmst_advance(uint64_t now_us)
{
    int next, shown;
    int focused = present_focus();
    g.now_ms = present_animation_time(now_us) / 1000u;
    if (focused != g.v.focused) {
        g.v.focused = focused;          /* MODERN-17: the gold edge and the hover follow the keyboard focus */
        g.dirty = 1;
    }
    /* MODERN-17: the art is prepared whenever a Modern pack is loaded, from the launch, so that a switch to Modern
     * shows its screens at once and its Intro runs on the launch's clock (Civ1RE prepared every edition's art before
     * admitting it, and ran every edition's intro concurrently from the launch, EV-111); it stays for the run, for
     * the play's Save and Load pages and a return to the title */
    if (present_modern_ready() && pmst_art.ready == 0) {
        (void)pmst_art_step();          /* one step a tick */
    }
    if (pmst_art.ready == 1 && !g.intro_on) {
        g.intro_on = 1;
        g.intro_origin = g.now_ms;
        if (!startup_scene() || g.flow.scene == PAMIGA_CORE_BIRTH || g.flow.scene == PAMIGA_CORE_SETUP) {
            g.intro_skipped = 1;        /* prepared after the core's intro: its Intro is over */
        }
    }
    next = present_modern_active() ? next_view() : V_NONE;
    if (next == V_MENU || next == V_PAGE || next == V_BIRTH || next == V_CUSTOM || next == V_FAME) {
        g.hold_until = g.now_ms + HOLD_MS;
    } else if (next == V_BRIEF) {
        g.hold_until = 0u;              /* after the briefing the core's play shows at once */
    }
    if (next != V_NONE && next != V_HOLD) {
        render(next);
    } else if (next == V_NONE) {
        g.view = V_NONE;
        g.page_live = 0;
    }
    shown = next != V_NONE && visible();
    if (shown != g.shown) {
        g.shown = shown;
        g.switched = 1;
        if (shown) {
            damage_all();
        }
    }
    if (pmst_art.ready == 0 && g.intro_on) {
        g.intro_skipped = 1;            /* prepared again later: the Intro is over */
    }
}

int pmst_shown(void)
{
    return g.shown;
}

int pmst_world_making(void)
{
#if CIV_OBSERVER
    return g.shown && g.view == V_BIRTH && !g.flow.world_done;
#else
    return 0;
#endif
}

int pmst_take_switch(void)
{
    int s = g.switched;
    g.switched = 0;
    return s;
}

const PresentFrame *pmst_frame(PresentRect *damage)
{
    out_init();
    *damage = g.out.damage;
    memset(&g.out.damage, 0, sizeof g.out.damage);
    return &g.out;
}

const PresentFrame *pmst_peek(void)
{
    out_init();
    return &g.out;
}

int pmst_cursor(PresentCursor *out, int *changed)
{
    static const uint32_t clear = 0u;
    int hide = g.shown && (g.view == V_INTRO || g.view == V_BIRTH || g.view == V_BLACK);
    *changed = hide != g.cursor_hidden;
    g.cursor_hidden = hide;
    if (!hide) {
        return 0;
    }
    out->argb = &clear;
    out->w = 1;
    out->h = 1;
    out->hx = 0;
    out->hy = 0;
    return 1;
}

void pmst_skip_intro(void)
{
    g.intro_skipped = 1;
}

const char *pmst_view_name(void)
{
    static const char *const names[] = {"game", "black", "intro", "menu", "birth", "page", "brief", "hold",
                                        "custom", "fame", "slots"};
    return g.shown && g.view > V_NONE && g.view <= V_SLOTS ? names[g.view] : names[0];
}

const char *pmst_diag(void)
{
    (void)snprintf(g.diag, sizeof g.diag,
                   "modern startup: art %s%s, view %d, shown %d, intro %s, core scene %d world %d birth skipped %d "
                   "title choice %d",
                   pmst_art.ready == 1 ? "ready" : pmst_art.ready < 0 ? "failed: " : "not prepared",
                   pmst_art.ready < 0 ? pmst_art.why : "", g.view, g.shown, g.intro_skipped ? "skipped" : "own clock",
                   g.flow.scene, g.flow.world_done, g.flow.birth_skipped, g.flow.title_choice);
    return g.diag;
}

/* ---- the input ------------------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static int key(HostEvent *out, int max, unsigned vk, unsigned scan, unsigned ch)
{
    if (max < 2) return 0;
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;
    out[0].vk = (uint16_t)vk;
    out[0].scan = (uint16_t)scan;
    out[0].ch = (uint16_t)(0x8000u | ch);
    out[1] = out[0];
    out[1].type = HOST_EV_KEYUP;
    out[1].ch = 0;
    return 2;
}

static uint16_t control(uint16_t parent, unsigned id)
{
    uint16_t h;
    unsigned count = 0;
    for (h = w16q_wnd_first(parent); h != 0u && count++ < 128u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}

static int modifier(unsigned vk)
{
    return vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x14u || vk == 0x90u || vk == 0x5Bu || vk == 0x5Cu;
}

/* a choice queued for the core: its item, then (choose) OK once its MenuZ polled the selection */
static void queue(int item, int choose, int kind)
{
    g_in.pending = item;
    g_in.choose = choose;
    g_in.stage = 0;
    g_in.dialog = 0;
    g_in.kind = kind;
    g_in.step = g.flow.setup.step;
    g_in.expires = g.now_ms + PENDING_MS;
    if (g.flow.menu_ready && g.flow.menu_kind == kind) g_in.dialog = g.flow.menu_dialog;
}

static int is_name_page(void)
{
    return g.view == V_PAGE && (g.page.page == PMST_PAGE_TRIBE_NAME || g.page.page == PMST_PAGE_LEADER_NAME);
}

/* the dialog of the name's EDIT (its Go Back 102) */
static uint16_t name_dialog(void)
{
    W16qWnd w;
    return g.flow.edit_window != 0u && w16q_wnd(g.flow.edit_window, &w) ? w.parent : 0u;
}

static int go_back(HostEvent *out, int max)
{
    g_in.pending = -1;
    if (is_name_page()) return core_click(control(name_dialog(), 102), out, max);
    if (g.page.page == PMST_PAGE_DIFFICULTY) return 0;
    return core_click(control(g.flow.menu_dialog, 102), out, max);
}

/* the name page's OK: the core's EDIT takes Enter (its loop makes WM_COMMAND 101, 1220:18B6) */
static int name_ok(HostEvent *out, int max)
{
    if (g.page.name_n == 0u) return 0;  /* OK is disabled for an empty name (Civ1RE) */
    return key(out, max, 0x0Du, 0x1Cu, 0x0Du);
}

static void activate(void)
{
    if (g.view == V_MENU) {
        queue(g.menu_sel, 1, PAMIGA_MENU_TITLE);
    } else if (g.view == V_PAGE && !is_name_page() && g.page.count > 0) {
        queue(g.page.selected, 1, PAMIGA_MENU_SETUP);
    }
}

static void select_row(int row)
{
    if (g.view == V_MENU) {
        if (row != g.menu_sel) g.dirty = 1;
        g.menu_sel = row;
    } else if (g.view == V_PAGE) {
        if (row != g.page.selected) g.dirty = 1;
        g.page.selected = row;
    }
}

/* the menu's and the setup pages' keys (civilization.c handle_startup_key, handle_new_game_key) */
static int list_key(const HostEvent *e, HostEvent *out, int max)
{
    unsigned vk = e->vk & 255u;
    int count = g.view == V_MENU ? PMST_MENU_ITEMS : g.page.count, row = g.view == V_MENU ? g.menu_sel : g.page.selected;
    int repeat = g_keys[vk];
    g_keys[vk] = 1;
    if (count < 1) return 0;
    switch (vk) {
    case 0x26u: case 0x25u:             /* Up, Left: the previous, round */
        select_row(row == 0 ? count - 1 : row - 1);
        return 0;
    case 0x28u: case 0x27u:             /* Down, Right: the next, round */
        select_row((row + 1) % count);
        return 0;
    case 0x24u: case 0x21u:             /* Home, Page Up */
        select_row(0);
        return 0;
    case 0x23u: case 0x22u:             /* End, Page Down */
        select_row(count - 1);
        return 0;
    case 0x0Du: case 0x20u:             /* Enter, Space */
        if (!repeat) activate();
        return 0;
    case 0x1Bu:                         /* Escape: Go Back (the title: nothing, Civ1RE's cancel) */
        return g.view == V_PAGE && !repeat ? go_back(out, max) : 0;
    default:
        break;
    }
    if (g.view == V_MENU && !repeat) {
        /* the title's accelerators (civ_startup_menu_accelerator) */
        static const char acc[PMST_MENU_ITEMS] = {'N', 'L', 'E', 'C', 'H', 'Q'};
        int i;
        for (i = 0; i < PMST_MENU_ITEMS; i++) {
            if (vk == (unsigned)acc[i]) {
                select_row(i);
                activate();
                break;
            }
        }
    }
    return 0;
}

/* MODERN-17: Customize World's choice: shown at once, and the core's radio of group q item i clicked (its Region,
 * 0x323 + 4q + i; the core keeps the choice in g_worldParams, which the page follows) */
static int custom_choose(int q, int i, HostEvent *out, int max)
{
    if (q < 0 || q >= PMST_CUSTOM_GROUPS || i < 0 || i >= PMST_CUSTOM_ITEMS) return 0;
    g.custom.sel[q] = i;
    g.custom.focus = q;
    g.dirty = 1;
    return core_click(control(g.custom_hwnd, CUSTOM_REGION + 4u * (unsigned)q + (unsigned)i), out, max);
}

/* Customize World's keys: Up and Down (Tab, Shift+Tab not told apart: Tab the next) a group, Left and Right its
 * choice, Enter OK, Escape Go Back (the core's Cancel) */
static int custom_key(const HostEvent *e, HostEvent *out, int max)
{
    unsigned vk = e->vk & 255u;
    int repeat = g_keys[vk], q = g.custom.focus;
    g_keys[vk] = 1;
    if (q < 0 || q >= PMST_CUSTOM_GROUPS) q = 0;
    switch (vk) {
    case 0x26u:                         /* Up */
        g.custom.focus = q == 0 ? PMST_CUSTOM_GROUPS - 1 : q - 1;
        g.dirty = 1;
        return 0;
    case 0x28u: case 0x09u:             /* Down, Tab */
        g.custom.focus = (q + 1) % PMST_CUSTOM_GROUPS;
        g.dirty = 1;
        return 0;
    case 0x25u:                         /* Left */
        return g.custom.sel[q] > 0 ? custom_choose(q, g.custom.sel[q] - 1, out, max) : 0;
    case 0x27u:                         /* Right */
        return g.custom.sel[q] < PMST_CUSTOM_ITEMS - 1 ? custom_choose(q, g.custom.sel[q] + 1, out, max) : 0;
    case 0x0Du: case 0x20u:             /* Enter, Space: OK */
        return repeat ? 0 : core_click(control(g.custom_hwnd, CUSTOM_OK), out, max);
    case 0x1Bu:                         /* Escape: Go Back */
        return repeat ? 0 : core_click(control(g.custom_hwnd, CUSTOM_CANCEL), out, max);
    default:
        return 0;
    }
}

/* the hover and the pressed option or button under the pointer */
static void pointer_at(int32_t x, int32_t y)
{
    int inside, pressed = -1;
    if (x != g.v.mx || y != g.v.my) g.dirty = 1;
    g.v.mx = x;
    g.v.my = y;
    inside = g.v.armed_button != PMST_BTN_NONE && pmst_contains(pmst_button_rect(g.v.armed_button), x, y);
    if (g_in.armed_option >= 0) {
        int hit = g.view == V_MENU     ? pmst_menu_hit(x, y)
                  : g.view == V_PAGE   ? pmst_page_hit(&g.page, x, y)
                  : g.view == V_CUSTOM ? pmst_custom_hit(x, y)
                                       : -1;
        pressed = hit == g_in.armed_option ? hit : -1;
    }
    g.v.inside = inside;
    g.v.pressed_option = pressed;
}

static int press(const HostEvent *e)
{
    int b, hit;
    g_in.mouse = 1;
    g_in.armed_option = -1;
    g.v.armed_button = PMST_BTN_NONE;
    if (g.view == V_MENU) {
        if (pmst_contains(pmst_button_rect(PMST_BTN_TITLE_OK), e->x, e->y)) g.v.armed_button = PMST_BTN_TITLE_OK;
        else g_in.armed_option = pmst_menu_hit(e->x, e->y);
    } else if (g.view == V_PAGE) {
        for (b = PMST_BTN_BACK; b <= PMST_BTN_OK; b++)
            if (pmst_button_enabled(&g.page, b) && pmst_contains(pmst_button_rect(b), e->x, e->y)) g.v.armed_button = b;
        hit = is_name_page() ? -1 : pmst_page_hit(&g.page, e->x, e->y);
        if (g.v.armed_button == PMST_BTN_NONE) g_in.armed_option = hit;
    } else if (g.view == V_CUSTOM) {
        for (b = PMST_BTN_BACK; b <= PMST_BTN_OK; b++)
            if (pmst_contains(pmst_button_rect(b), e->x, e->y)) g.v.armed_button = b;
        if (g.v.armed_button == PMST_BTN_NONE) g_in.armed_option = pmst_custom_hit(e->x, e->y);
    }
    pointer_at(e->x, e->y);
    g.dirty = 1;
    return 0;
}

static int release(const HostEvent *e, HostEvent *out, int max)
{
    int n = 0, button = g.v.armed_button, option = g_in.armed_option;
    int ours = e->frame == PI_FRAME_MODERN && e->ch != PI_CH_CAPTURE_LOST && g.shown;
    g_in.mouse = 0;
    if (ours) pointer_at(e->x, e->y);
    if (ours && g.view == V_CUSTOM) {
        if (button != PMST_BTN_NONE && g.v.inside)
            n = core_click(control(g.custom_hwnd, button == PMST_BTN_OK ? CUSTOM_OK : CUSTOM_CANCEL), out, max);
        else if (option >= 0 && g.v.pressed_option == option)
            n = custom_choose(option / PMST_CUSTOM_ITEMS, option % PMST_CUSTOM_ITEMS, out, max);
    } else if (ours && button != PMST_BTN_NONE && g.v.inside) {
        if (button == PMST_BTN_TITLE_OK || (button == PMST_BTN_OK && !is_name_page())) activate();
        else if (button == PMST_BTN_OK) n = name_ok(out, max);
        else if (button == PMST_BTN_BACK) n = go_back(out, max);
    } else if (ours && option >= 0 && g.v.pressed_option == option) {
        int dbl = g_in.last_option == option && g.now_ms - g_in.last_click < DOUBLE_MS;
        select_row(option);
        if (dbl) {
            activate();                 /* a double click selects and activates (OK) */
            g_in.last_option = -1;
        } else {
            g_in.last_option = option;
            g_in.last_click = g.now_ms;
        }
    }
    g.v.armed_button = PMST_BTN_NONE;
    g.v.inside = 0;
    g.v.pressed_option = -1;
    g_in.armed_option = -1;
    g.dirty = 1;
    return n;
}

/* the name page's printable key past 31 characters is held back (the core's EDIT has no limit of its own) */
static int over_capacity(unsigned ch)
{
    size_t sel = g.page.sel_a > g.page.sel_b ? g.page.sel_a - g.page.sel_b : g.page.sel_b - g.page.sel_a;
    return ch >= 0x20u && ch != 0x7Fu && g.page.name_n - sel >= PMST_NAME_MAX;
}
#endif

int pmst_input_owned(const HostEvent *e)
{
#if CIV_OBSERVER
    unsigned vk = e->vk & 255u;
    if (e->type == HOST_EV_KEYUP && (g_keys[vk] || g_pass[vk])) return 1;
    if (g_in.mouse && (e->type == HOST_EV_LBUTTONUP || e->type == HOST_EV_MOUSEMOVE)) return 1;
    return g.shown;
#else
    (void)e;
    return 0;
#endif
}

int pmst_input_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    unsigned vk = e->vk & 255u;
    if (max < 1) return 0;
    if (e->type == HOST_EV_KEYUP && g_pass[vk]) {
        g_pass[vk] = 0;
        out[0] = *e;
        out[0].frame = 0;
        return 1;
    }
    if (e->type == HOST_EV_KEYUP && g_keys[vk]) {
        g_keys[vk] = 0;
        return 0;
    }
    if (e->type == HOST_EV_QUIT) {
        out[0] = *e;
        out[0].frame = 0;
        return 1;
    }
    if (e->type == HOST_EV_LBUTTONUP && g_in.mouse) return release(e, out, max);
    if (!g.shown) {
        /* the screens went: a key passes as it is, a point of their canvas is dropped */
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR) {
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        return 0;
    }
    if (e->type == HOST_EV_MOUSEMOVE) {
        if (e->frame == PI_FRAME_MODERN) pointer_at(e->x, e->y);
        return 0;
    }
    if (e->type == HOST_EV_RBUTTONDOWN || e->type == HOST_EV_RBUTTONUP) return 0;
    if (e->type == HOST_EV_LBUTTONDOWN && e->frame != PI_FRAME_MODERN) {
        g_in.mouse = 1;                 /* a press of the frame before: taken, its release too */
        return 0;
    }
    switch (g.view) {
    case V_INTRO:
        if ((e->type == HOST_EV_KEYDOWN && !modifier(vk)) || e->type == HOST_EV_LBUTTONDOWN) {
            if (e->type == HOST_EV_KEYDOWN) g_keys[vk] = 1;
            else g_in.mouse = 1;
            /* the global skip: the Intro to its menu, and the core's intro too while it plays */
            g.intro_skipped = 1;
            if (g.flow.scene == PAMIGA_CORE_INTRO && !g_in.intro_sent) {
                g_in.intro_sent = 1;
                return key(out, max, 0x1Bu, 1u, 0x1Bu);
            }
        } else if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
        }
        return 0;
    case V_BIRTH:
        if ((e->type == HOST_EV_KEYDOWN && !modifier(vk)) || e->type == HOST_EV_LBUTTONDOWN) {
            if (e->type == HOST_EV_KEYDOWN) g_keys[vk] = 1;
            else g_in.mouse = 1;
            /* the story is skipped once the world is made (civ_new_game_skip_story): the core's Birth with it.
             * MODERN-18: before the world is made the press is kept, as the DOS and Windows graphics keep it in the
             * core's queue: the Birth is skipped as soon as the core takes it (pmst_input_release) */
            if (pmst_birth_press(g.flow.scene == PAMIGA_CORE_BIRTH, g.flow.world_done, g.flow.birth_skipped,
                                 &g_in.birth_sent, &g_in.birth_early)) {
                return key(out, max, 0x1Bu, 1u, 0x1Bu);
            }
        } else if (e->type == HOST_EV_KEYDOWN) {
            g_keys[vk] = 1;
        }
        return 0;
    case V_MENU:
        if (e->type == HOST_EV_KEYDOWN) return list_key(e, out, max);
        if (e->type == HOST_EV_LBUTTONDOWN) return press(e);
        return 0;
    case V_PAGE:
        if (!is_name_page()) {
            if (e->type == HOST_EV_KEYDOWN) return list_key(e, out, max);
            if (e->type == HOST_EV_LBUTTONDOWN) return press(e);
            return 0;
        }
        if (e->type == HOST_EV_LBUTTONDOWN) return press(e);
        if (e->type == HOST_EV_KEYDOWN && vk == 0x1Bu) {
            int repeat = g_keys[vk];
            g_keys[vk] = 1;
            return repeat ? 0 : go_back(out, max);
        }
        if (e->type == HOST_EV_KEYDOWN && vk == 0x0Du) {
            /* Enter: the name's OK; an empty name keeps the page (OK disabled) */
            if (g.page.name_n == 0u) {
                g_keys[vk] = 1;
                return 0;
            }
            g_pass[vk] = 1;
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_CHAR) {
            unsigned ch = e->type == HOST_EV_CHAR ? (e->ch & 0xFFu) : (e->ch & 0x8000u) ? (e->ch & 0xFFu) : 0u;
            if (over_capacity(ch)) {
                if (e->type == HOST_EV_KEYDOWN) g_keys[vk] = 1;
                return 0;
            }
            if (e->type == HOST_EV_KEYDOWN) g_pass[vk] = 1;
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        return 0;
    case V_BRIEF:
        if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_CHAR) {
            /* once the core's wait has flushed its input (10E8:1251) its key goes to it as it is */
            if (!g.flow.brief_ready) {
                if (e->type == HOST_EV_KEYDOWN) g_keys[vk] = 1;
                return 0;
            }
            if (e->type == HOST_EV_KEYDOWN) g_pass[vk] = 1;
            out[0] = *e;
            out[0].frame = 0;
            return 1;
        }
        if (e->type == HOST_EV_LBUTTONDOWN) {
            g_in.mouse = 1;
            return g.flow.brief_ready ? key(out, max, 0x0Du, 0x1Cu, 0x0Du) : 0;
        }
        return 0;
    case V_CUSTOM:
        if (e->type == HOST_EV_KEYDOWN) return custom_key(e, out, max);
        if (e->type == HOST_EV_LBUTTONDOWN) return press(e);
        return 0;
    case V_FAME:
        /* the Hall of Fame waits for a key (ShowHallOfFame): any key or click is its Enter, once a press */
        if ((e->type == HOST_EV_KEYDOWN && !modifier(vk)) || e->type == HOST_EV_LBUTTONDOWN) {
            int repeat = e->type == HOST_EV_KEYDOWN && g_keys[vk];
            if (e->type == HOST_EV_KEYDOWN) g_keys[vk] = 1;
            else g_in.mouse = 1;
            return repeat ? 0 : key(out, max, 0x0Du, 0x1Cu, 0x0Du);
        }
        if (e->type == HOST_EV_KEYDOWN) g_keys[vk] = 1;
        return 0;
    default:
        if (e->type == HOST_EV_KEYDOWN) g_keys[vk] = 1;
        else if (e->type == HOST_EV_LBUTTONDOWN) g_in.mouse = 1;
        return 0;                       /* the black of the preparation, a held screen: nothing for the core */
    }
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}

int pmst_birth_press(int scene_birth, int world_done, int skipped, int *sent, int *early)
{
    if (scene_birth && world_done && !skipped && !*sent) {
        *sent = 1;
        return 1;
    }
    if (!*sent && !skipped && !(scene_birth && world_done)) {
        *early = 1;
    }
    return 0;
}

int pmst_birth_release(int birth_view, int scene_birth, int world_done, int skipped, int *sent, int *early)
{
    if (*early && (!birth_view || skipped)) {
        *early = 0;                     /* the Birth went (or was skipped) before the world was made */
    } else if (*early && scene_birth && world_done && !*sent) {
        *early = 0;
        *sent = 1;
        return 1;
    }
    return 0;
}

int pmst_input_release(HostEvent *out, int max)
{
#if CIV_OBSERVER
    int n;
    const PamigaFlow *f = &g.flow;
    if (f->scene != PAMIGA_CORE_BIRTH) g_in.birth_sent = 0;
    if (f->scene != PAMIGA_CORE_INTRO && f->scene != PAMIGA_CORE_BOOT) g_in.intro_sent = 0;
    /* MODERN-18: the kept press skips the Birth now that the core takes it (the press's own Escape, as above) */
    if (max >= 3 && pmst_birth_release(g.view == V_BIRTH, f->scene == PAMIGA_CORE_BIRTH, f->world_done,
                                       f->birth_skipped, &g_in.birth_sent, &g_in.birth_early)) {
        return key(out, max, 0x1Bu, 1u, 0x1Bu);
    }
    if (g_in.pending < 0 || max < 3) return 0;
    /* the screens gone, a changed scene or page, an old dialog: the queued choice is dropped */
    if (!g.shown || (g.view != V_MENU && g.view != V_PAGE && g.view != V_HOLD) ||
        (g_in.kind == PAMIGA_MENU_SETUP && (f->scene != PAMIGA_CORE_SETUP || f->setup.step != g_in.step)) ||
        (g_in.kind == PAMIGA_MENU_TITLE && f->scene != PAMIGA_CORE_BOOT && f->scene != PAMIGA_CORE_INTRO &&
         f->scene != PAMIGA_CORE_TITLE) ||
        g.now_ms >= g_in.expires || (g_in.dialog != 0u && f->menu_dialog != g_in.dialog)) {
        g_in.pending = -1;
        return 0;
    }
    if (g_in.kind == PAMIGA_MENU_TITLE && f->scene == PAMIGA_CORE_INTRO && !g_in.intro_sent) {
        /* the Modern menu while the core's intro still plays: the core's intro is skipped to its menu first */
        g_in.intro_sent = 1;
        return key(out, max, 0x1Bu, 1u, 0x1Bu);
    }
    if (!f->menu_ready || f->menu_kind != g_in.kind) return 0;
    if (g_in.pending >= f->menu_items || g_in.pending >= 21) {
        g_in.pending = -1;
        return 0;
    }
    if (g_in.stage == 0) {
        n = core_click(f->menu_item[g_in.pending], out, max);
        if (n != 0) {
            g_in.dialog = f->menu_dialog;
            g_in.poll = f->menu_polls;
            g_in.stage = 1;
        }
        return n;
    }
    if (f->menu_polls == g_in.poll || f->menu_selection != g_in.pending) return 0;
    g_in.pending = -1;
    return g_in.choose ? core_click(control(f->menu_dialog, 101), out, max) : 0;
#else
    (void)out;
    (void)max;
    return 0;
#endif
}

void pmst_note_input(const HostEvent *e)
{
#if CIV_OBSERVER
    /* MODERN-17: the global skip (Civ1RE, EV-111): a key or click that ends the core's intro while another graphics
     * shows it ends the Modern Intro too, so a switch to Modern then shows its menu */
    if (e == NULL || g.shown || g.flow.scene != PAMIGA_CORE_INTRO) return;
    if ((e->type == HOST_EV_KEYDOWN && !modifier(e->vk & 255u)) || e->type == HOST_EV_LBUTTONDOWN)
        g.intro_skipped = 1;
#else
    (void)e;
#endif
}

/* ---- MODERN-17: the Load and Save pages (present/slots.c's back end) ------------------------------------------- */
#if CIV_OBSERVER
static void slot_describe(PmstSlots *s, int i, const PdosSlotHeader *h)
{
    char year[16];
    size_t n, k;
    int y;
    s->ntext[i] = 0u;
    s->nyear[i] = 0u;
    if (h == NULL) {                    /* a file the core would not take: its name */
        s->ntext[i] = pmst_cp1252((const uint8_t *)s->file[i], strlen(s->file[i]), s->text[i], PMST_SLOT_TEXT);
        return;
    }
    for (n = 0; n < sizeof h->leader && h->leader[n] != 0u; n++) {
    }
    k = pmst_cp1252(h->leader, n, s->text[i], PMST_SLOT_TEXT);
    for (n = 0; n < sizeof h->civ && h->civ[n] != 0u; n++) {
    }
    if (n > 0u && k + 2u < PMST_SLOT_TEXT) {
        s->text[i][k++] = ',';
        s->text[i][k++] = ' ';
        k += pmst_cp1252(h->civ, n, s->text[i] + k, PMST_SLOT_TEXT - k);
    }
    s->ntext[i] = k;
    y = h->year < 0 ? -(int)h->year : (int)h->year;
    (void)snprintf(year, sizeof year, "%d %s", y, h->year < 0 ? "BC" : "AD");
    s->nyear[i] = pmst_cp1252((const uint8_t *)year, strlen(year), s->year[i], 16u);
}

/* what the page shows of the pointer: a change redraws it */
static int slot_look(const PmstSlots *s)
{
    int b, k = (pmst_slot_hit(s->mx, s->my) + 1) * 8;
    for (b = PMST_BTN_BACK; b <= PMST_BTN_OK; b++)
        if (pmst_contains(pmst_button_rect(b), s->mx, s->my)) k += b;
    return k;
}
#endif

int pmst_slots_pending(void)
{
#if CIV_OBSERVER
    return pmst_art.ready == 1 && visible() ? g.slots_pending : 0;
#else
    return 0;
#endif
}

int pmst_slots_open(void)
{
#if CIV_OBSERVER
    static HostDataFile files[PDOS_SLOTS_FILES];
    HostDataFile slot[PDOS_SLOTS_N];
    PmstSlots *s = &g.slots;
    uint8_t *file, *scratch;
    int n, i;
    if (pmst_slots_pending() == 0) return 0;
    file = (uint8_t *)host_alloc(PDOS_SLOTS_FILE_CAP);    /* never NULL (host.h) */
    scratch = (uint8_t *)host_alloc(PDOS_SLOTS_IMAGE);
    memset(s, 0, sizeof *s);
    s->save = g.slots_pending == 2;
    s->armed_row = s->last_row = -1;
    s->mx = s->my = -1;
    n = host_data_list("SAV", files, PDOS_SLOTS_FILES);
    if (n < 0) n = 0;
    if (n > PDOS_SLOTS_FILES) n = PDOS_SLOTS_FILES;
    if (!pdos_slots_free_name(files, n, s->free_name)) s->free_name[0] = '\0';
    memset(slot, 0, sizeof slot);
    (void)pdos_slots_order(files, n, slot);
    for (i = 0; i < PMST_SLOTS && i < PDOS_SLOTS_N; i++) {
        PdosSlotHeader h;
        uint32_t size = 0;
        memset(&h, 0, sizeof h);
        memcpy(s->file[i], slot[i].name, 13);
        s->file[i][12] = '\0';
        if (s->file[i][0] == '\0') continue;
        if (host_data_read(s->file[i], file, PDOS_SLOTS_FILE_CAP, &size) == HOST_DATA_OK &&
            pdos_slots_header(file, size, scratch, &h))
            slot_describe(s, i, &h);
        else
            slot_describe(s, i, NULL);
        if (s->save && g.last_slot[0] != '\0' && strcmp(s->file[i], g.last_slot) == 0) s->sel = i;
    }
    host_free(file);
    host_free(scratch);
    g.slots_live = 1;
    g.dirty = 1;
    return 1;
#else
    return 0;
#endif
}

int pmst_slots_input(const HostEvent *e, char name[13])
{
#if CIV_OBSERVER
    PmstSlots *s = &g.slots;
    int32_t x = -1, y = -1;
    int r, before_sel = s->sel, before_row = s->armed_row, before_button = s->armed_button, before_in = s->inside;
    int before_look = slot_look(s);
    if (!g.slots_live) return PRESENT_SLOTS_CANCELLED;
    if (e->type == HOST_EV_QUIT) return PRESENT_SLOTS_CANCELLED;
    if (e->frame == PI_FRAME_MODERN && e->ch != PI_CH_CAPTURE_LOST) {
        x = e->x;
        y = e->y;
    }
    r = pmst_slots_step(s, e->type, e->vk, x, y, g.now_ms, name);
    if (s->sel != before_sel || s->armed_row != before_row || s->armed_button != before_button ||
        s->inside != before_in || slot_look(s) != before_look)
        g.dirty = 1;
    if (r == 0) return PRESENT_SLOTS_GOING;
    g.slots_live = 0;
    g.dirty = 1;
    if (r > 0) {
        memcpy(g.last_slot, name, 13);
        g.last_slot[12] = '\0';
        if (!s->save && present_game_made() == 0) {
            g.load_hold = 1;            /* MODERN-35: a load from the title: this page kept through it */
            g.load_t0 = g.now_ms;
        }
        return PRESENT_SLOTS_CHOSEN;
    }
    return PRESENT_SLOTS_CANCELLED;
#else
    (void)e;
    (void)name;
    return PRESENT_SLOTS_CANCELLED;
#endif
}

int pmst_slots_key_filter(const HostEvent *e)
{
#if CIV_OBSERVER
    unsigned vk;
    if (e == NULL || g.slots_live || (e->type != HOST_EV_KEYDOWN && e->type != HOST_EV_KEYUP)) return 0;
    vk = e->vk & 255u;
    if (!g.slots.keys[vk]) return 0;    /* a key the closed page took: it stays the page's until its release */
    if (e->type == HOST_EV_KEYUP) g.slots.keys[vk] = 0;
    return 1;
#else
    (void)e;
    return 0;
#endif
}

int pmst_key_held(const HostEvent *e)
{
#if CIV_OBSERVER
    unsigned vk;
    if (e == NULL || (e->type != HOST_EV_KEYDOWN && e->type != HOST_EV_KEYUP)) return 0;
    vk = e->vk & 255u;
    return g_keys[vk] || g_pass[vk];
#else
    (void)e;
    return 0;
#endif
}

int pmst_slots_live(void)
{
    return g.slots_live;
}

void pmst_slots_close(void)
{
    if (g.slots_live) g.dirty = 1;
    g.slots_live = 0;
    g.slots.armed_row = -1;
    g.slots.armed_button = PMST_BTN_NONE;
    g.slots.inside = 0;
}
