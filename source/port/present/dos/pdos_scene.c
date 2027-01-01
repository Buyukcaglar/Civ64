/*
 * pdos_scene.c - the scene stack (pdos_scene.h; extension D4a; ext-d1-draft-B.md 9.2).  Pure apart
 * from the table resolution at reset, which reads the observer's fixed tables (obs_callsite,
 * obs_probe_phases) when the observer is compiled in.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_common.h"
#include "pdos_scene.h"

typedef struct Slot {
    const PdosSceneRow *row;
    uint16_t hwnd;              /* the bound dialog window, 0: none yet */
    uint8_t pending;            /* a window-bound row whose window has not been created yet */
    uint16_t p_id;              /* the entry probe's key, return address and call-site row (for the
                                   re-targeting of a pending row by the dialog template) */
    uint32_t p_ra;
    int16_t p_site;
} Slot;

static Slot g_stack[PDOS_SCENE_DEPTH];
static int g_depth;
static int16_t g_site[PDOS_SCENE_ROWS];      /* entry call-site row of obs_callsite, -1: none */
static int16_t g_xsite[PDOS_SCENE_ROWS];     /* exit call-site row, -1: none */
static uint8_t g_ok[PDOS_SCENE_ROWS];        /* the row is configured (1) or refused (0) */
static uint8_t g_ready[PDOS_SCENE_ROWS];
static int g_config_errors;
static uint32_t g_serial;
static void (*g_listener)(const PdosSceneRow *r, int entered, uint64_t t_us);
static uint64_t g_now;

static void notify(const PdosSceneRow *r, int entered)
{
    g_serial++;
    if (g_listener != NULL) {
        g_listener(r, entered, g_now);
    }
}

void pdos_scene_reset(void)
{
    int i;
    g_depth = 0;
    g_serial++;
    g_config_errors = 0;
    g_now = 0u;
    memset(g_stack, 0, sizeof g_stack);
    memset(g_ready, 0, sizeof g_ready);
    for (i = 0; i < PDOS_SCENE_ROWS; i++) {
        const PdosSceneRow *r = &pdos_scene_rows[i];
        int bad = 0;
        g_site[i] = -1;
        g_xsite[i] = -1;
#if CIV_OBSERVER
        if (r->entry != PDOS_NO_KEY) {
            uint32_t a = OBS_PROBES[r->entry].addr;
            uint8_t ph = obs_probe_phases(a);
            if ((ph & OBS_ENTER) == 0u) {
                bad = 1;
            }
            if (r->exit == PDOS_NO_KEY && (ph & OBS_EXIT) == 0u) {
                bad = 1;                                  /* an exit-0 row needs its key's exit (RV2-1) */
            }
            if (r->ra != 0u) {
                g_site[i] = (int16_t)obs_callsite(a, r->ra);
                if (g_site[i] < 0) {
                    bad = 1;                              /* RV2-4: an unresolved pair */
                }
            }
            if (r->exit != PDOS_NO_KEY) {
                uint32_t xa = OBS_PROBES[r->exit].addr;
                if ((obs_probe_phases(xa) & r->exit_at) == 0u) {
                    bad = 1;
                }
                if (r->exit_ra != 0u) {
                    g_xsite[i] = (int16_t)obs_callsite(xa, r->exit_ra);
                    if (g_xsite[i] < 0) {
                        bad = 1;
                    }
                }
            }
        }
#endif
        g_ok[i] = (uint8_t)(bad ? 0 : 1);
        if (bad) {
            g_config_errors++;
            pdos_diag_note(PDOS_DIAG_SCENE_CONFIG);
        }
        (void)r;
    }
}

int pdos_scene_config_errors(void)
{
    return g_config_errors;
}

/* the call-site filter: the resolved row when there is one, else the return address itself (every
 * key of the observer's table returns far, so the full address is the call site) */
static int ra_match(uint32_t want, int16_t site, const ObsProbe *p)
{
    if (want == 0u) {
        return 1;
    }
    if (site >= 0) {
        return p->site == site;
    }
    return p->ra == want;
}

static int entry_match(int i, uint16_t id, uint32_t ra, int16_t psite, int *specific)
{
    const PdosSceneRow *r = &pdos_scene_rows[i];
    ObsProbe fake;
    if (!g_ok[i] || r->entry == PDOS_NO_KEY || r->entry != id) {
        return 0;
    }
    memset(&fake, 0, sizeof fake);
    fake.ra = ra;
    fake.site = psite;
    *specific = r->ra != 0u;
    return ra_match(r->ra, g_site[i], &fake);
}

/* the best row for an entry probe: a row that names the call site beats one that accepts any, then
 * the lowest row number; `dlg` >= 0 restricts to rows of that template */
static int best_row(uint16_t id, uint32_t ra, int16_t psite, int dlg)
{
    /* MODERN-37: the ids some row enters by (the table is constant): another id matches no row (entry_match) */
    static uint8_t has_entry[0x10000u / 8u];
    static int has_ready;
    int i, best = -1, best_spec = -1;
    if (!has_ready) {
        for (i = 0; i < PDOS_SCENE_ROWS; i++) {
            uint16_t e = pdos_scene_rows[i].entry;
            has_entry[e >> 3] = (uint8_t)(has_entry[e >> 3] | (1u << (e & 7u)));
        }
        has_ready = 1;
    }
    if ((has_entry[id >> 3] & (1u << (id & 7u))) == 0u) {
        return -1;
    }
    for (i = 0; i < PDOS_SCENE_ROWS; i++) {
        int spec = 0;
        if (dlg >= 0 && (int)pdos_scene_rows[i].dlg != dlg) {
            continue;
        }
        if (entry_match(i, id, ra, psite, &spec) && spec > best_spec) {
            best = i;
            best_spec = spec;
        }
    }
    return best;
}

static void pop_to(int level)
{
    while (g_depth > level) {
        g_depth--;
        notify(g_stack[g_depth].row, 0);
    }
}

static void push_row(int i, const ObsProbe *p)
{
    Slot *s;
    if (g_depth >= PDOS_SCENE_DEPTH) {
        pdos_diag_note(PDOS_DIAG_SCENE_DEEP);
        return;
    }
    s = &g_stack[g_depth];
    s->row = &pdos_scene_rows[i];
    s->hwnd = 0u;
    s->pending = (uint8_t)(s->row->dlg != 0u);
    s->p_id = p->id;
    s->p_ra = p->ra;
    s->p_site = p->site;
    g_depth++;
    notify(s->row, 1);
}

void pdos_scene_on_probe(const ObsProbe *p)
{
    int level, i;
    int own_done = 0;
    g_now = p->t_us;
    /* pops first, from the top: a slot whose exit trigger this probe is pops with everything above it.
     * The scan goes on below it: one probe can be the trigger of several slots, a configured exit of
     * one row (Play on EARTH ends at the return of BeginWorldCreation) and the own exit of the row
     * below it (Start a New Game).  A return pairs with one entry only (own_done), so a recursive
     * entry of one function pops one level per return. */
    for (level = g_depth - 1; level >= 0; level--) {
        const Slot *s = &g_stack[level];
        const PdosSceneRow *r = s->row;
        int hit = 0;
        i = (int)(r - pdos_scene_rows);
        if (r->exit == PDOS_NO_KEY) {
            /* the exit of the entry function; a window-bound row whose window exists stays until its
             * window goes (the dialog function returns once the window is open) */
            if (p->phase == OBS_EXIT && p->id == r->entry && !(r->dlg != 0u && !s->pending) &&
                (s->p_ra == p->ra) && !own_done) {
                hit = 1;
                own_done = 1;
            }
        } else if (p->id == r->exit && p->phase == r->exit_at &&
                   ra_match(r->exit_ra, g_xsite[i], p)) {
            hit = 1;
        }
        if (hit) {
            pop_to(level);
        }
    }
    if (p->phase != OBS_ENTER) {
        return;
    }
    i = best_row(p->id, p->ra, p->site, -1);
    if (i >= 0) {
        push_row(i, p);
    }
}

void pdos_scene_on_event(const ObsEvent *e)
{
    int level;
    g_now = e->t_us;
    if (e->type == OBS_DLG_CREATE) {
        /* extension D5a (O3, D4a record "What is left"): every pending window-bound slot is considered,
         * from the top: the first whose row's template is the dialog's, or that the dialog's template
         * re-targets, is bound.  Only when none is, the topmost pending slot is withdrawn (no row for this
         * template: its speculative push).  Every window-bound row is a GR_DialogOpen 1098:124F entry
         * (pdos_scene_tab.c), which creates exactly its own dialog, so in a correct run the topmost pending
         * slot is the one bound; a lower one is bound only if an inner push was spurious. */
        int top = -1;
        for (level = g_depth - 1; level >= 0; level--) {
            Slot *s = &g_stack[level];
            int j;
            if (!s->pending) {
                continue;
            }
            if (top < 0) {
                top = level;
            }
            if (s->row->dlg == e->u.create.tmpl) {
                s->pending = 0;
                s->hwnd = e->hwnd;
                g_serial++;
                return;
            }
            /* the dialog's template picks the row among those that share the call site */
            j = e->u.create.tmpl != 0u ? best_row(s->p_id, s->p_ra, s->p_site, (int)e->u.create.tmpl) : -1;
            if (j >= 0) {
                const PdosSceneRow *old = s->row;
                s->row = &pdos_scene_rows[j];
                s->pending = 0;
                s->hwnd = e->hwnd;
                notify(old, 0);
                notify(s->row, 1);
                return;
            }
        }
        if (top >= 0) {
            pop_to(top);                                    /* no row for this template: withdrawn */
            return;
        }
    } else if (e->type == OBS_WND_DESTROY) {
        for (level = 0; level < g_depth; level++) {
            if (g_stack[level].hwnd != 0u && g_stack[level].hwnd == e->hwnd) {
                pop_to(level);
                return;
            }
        }
    }
}

const PdosSceneRow *pdos_scene_top(void)
{
    return g_depth > 0 ? g_stack[g_depth - 1].row : NULL;
}

int pdos_scene_depth(void)
{
    return g_depth;
}

const PdosSceneRow *pdos_scene_at(int level)
{
    return level >= 0 && level < g_depth ? g_stack[level].row : NULL;
}

uint16_t pdos_scene_hwnd_at(int level)
{
    return level >= 0 && level < g_depth ? g_stack[level].hwnd : 0u;
}

uint32_t pdos_scene_serial(void)
{
    return g_serial;
}

void pdos_scene_listen(void (*fn)(const PdosSceneRow *r, int entered, uint64_t t_us))
{
    g_listener = fn;
}

void pdos_scene_set_ready(uint16_t row, int ready)
{
    if (row >= 1u && row <= PDOS_SCENE_ROWS) {
        g_ready[row - 1u] = (uint8_t)(ready != 0);
        g_serial++;
    }
}

int pdos_scene_is_ready(uint16_t row)
{
    return row >= 1u && row <= PDOS_SCENE_ROWS && g_ready[row - 1u] != 0u;
}

const PdosSceneRow *pdos_scene_top_non_r(void)
{
    int level;
    for (level = g_depth - 1; level >= 0; level--) {
        if (g_stack[level].row->cls != PDOS_R) {
            return g_stack[level].row;
        }
    }
    return NULL;
}

int pdos_scene_wants_n(void)
{
    const PdosSceneRow *r = pdos_scene_top_non_r();
    return r != NULL && r->cls == PDOS_N && pdos_scene_is_ready(r->row);
}

int pdos_scene_row_index(const PdosSceneRow *r)
{
    if (r >= pdos_scene_rows && r < pdos_scene_rows + PDOS_SCENE_ROWS) {
        return (int)(r - pdos_scene_rows);
    }
    return -1;
}
