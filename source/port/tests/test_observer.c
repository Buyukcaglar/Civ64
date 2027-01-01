/*
 * test_observer.c - the presentation observer (extension D3a; extension prompt 5.2 O1..O4, O7;
 * claude/port/docs/verify/ext-d1-draft-A.md 3..7, 13.4):
 * - the probe table (vm_probe_install): 256 keys, the 257th refused, duplicates, address 0 and a
 *   missing hook refused (the table then empty), colliding addresses each found under its own id,
 *   a colliding address that is not a key not reported;
 * - the hooks in fr_enter and fr_leave: a far BP frame (arguments at the entry, AX/DX and the
 *   return address at the exit), a near BP frame (the offset of the return address only), an
 *   FR_NONE frame (the arguments above the register pushes and the locals), the generated
 *   OBS_PROBES[] (235 keys) and OBS_CALLSITES[] with a real frame (RandomBelow's exit and the row
 *   of its call site), the near-callee comparison of obs_callsite_in;
 * - the readers (w16q_rd*, w16q_read, w16q_strn): selector 0, a never-allocated, a released and a
 *   code selector, an offset beyond the limit, a huge block read across its tiles, g_randSeed read
 *   as zeros with a diagnostic; in the checked build no out-of-range record and no last-writer
 *   change; w16q_wnd_client_vis equal to w16_wnd_client_vis;
 * - the spin test (draft A 6.4): with probes and events in a GetTickCount loop every clock query
 *   is classified as without them (vm_steps and the virtual clock unchanged by the observer);
 * - O4 (checked build): a listener that steps, posts, advances the clock, marks the screen dirty,
 *   writes emulated memory, allocates a handle, enters a frame or changes a register faults
 *   ("O4: ..." or "O4 sentinel: ..."), as does a probe handler that steps; an event emitted inside
 *   the guard faults (checked) or is dropped and counted (release); a listener installing a new
 *   table faults (checked) or is refused (release), the table unchanged; w16_obs_reset after each;
 * - one event of each emitted type through the w16 fixtures (window and dialog creation,
 *   z-order, showing, activation, focus, text, enabling, geometry, a push button, an EDIT, a list
 *   box, menu tracking, the keyboard move loop, drawing on the screen and on a bitmap, damage,
 *   bitmaps, palettes, the cursor, sounds, the screen size) with the queries read inside the
 *   callbacks (at OBS_WND_DESTROY the region queries give an empty region); OBS_CTL_CHECK has no
 *   emission site (no w16 button keeps a check state; A2);
 * - extension D5b: w16q_msgbox (draft A 5.2) against w16's own MessageBox at the box's create, show and
 *   destroy;
 * - extension D6fS-a: w16q_wnd_vis_skip and w16q_wnd_client_vis_skip (a window under a top-level window skipped,
 *   nothing skipped equal to w16q_wnd_vis / w16q_wnd_client_vis, the open popup's overlay ignored at OBS_MENU_OPEN,
 *   an invalid handle), w16q_upd_pending (none after the messages are pumped, a window invalidated, a rectangle off
 *   it, painted), w16q_menu_saved at OBS_MENU_OPEN (the popup's frame with its shadow, the screen's pixels from
 *   before the loop; no other level; none after the loop);
 * - the cost (Open A5): ns per event with and without a listener, per frame without a table, with
 *   a table that misses and with a hit (printed as OBS_COST, not a pass condition).
 * Under CIV_OBSERVER 0 (the CheckedNoObs build) the observer is compiled out: nothing to test.
 *
 * Usage: test_observer <gamedata> <outdir>
 */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../core/gen/civ_dispatch.h"
#include "../core/gen/civ_frames.h"
#include "../core/gen/civ_layout.h"
#include "../platform/w16/clock.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "../platform/w16/w16_obs.h"
#include "../present/observe.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL line %d: ", __LINE__);                                               \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

#if CIV_OBSERVER

#define PROC_CODE 0xFF000040u
#define DLG_CODE 0xFF000044u
#define HINST 0x1422u
#define CLS_OFF 0x40u
#define TITLE_OFF 0x60u
#define WC_OFF 0x80u
#define RECT_OFF 0xC0u
#define MSG_OFF 0xE0u
#define TEXT_OFF 0x140u
#define PAL_OFF 0x200u

#define S_POPUP 0x80000000u
#define S_CHILD 0x40000000u
#define S_VISIBLE 0x10000000u
#define S_CAPTION 0x00C00000u
#define S_SYSMENU 0x00080000u

static uint16_t g_sel;
#define BUF(off) VM_PTR(g_sel, (uint16_t)(off))

/* ---- the test listener ------------------------------------------------------------------------- */
#define SEQ_MAX 4096
typedef struct Seen {
    uint32_t n[OBS_EVENT_TYPES];
    ObsEvent last[OBS_EVENT_TYPES];
    uint32_t ndraw[OBS_OP_EXPOSE + 1];
    ObsDraw draw[OBS_OP_EXPOSE + 1];
    uint16_t seq_type[SEQ_MAX];
    uint16_t seq_hwnd[SEQ_MAX];
    int nseq;
    /* read inside the callbacks */
    int create_ok;
    char create_cls[40];
    int menu_depth;
    char text[64];
    int pressed;
    W16qEdit edit;
    int lb_n;
    int lb_sel;
    int lb_ih, edit_ih;                 /* w16q_lb_item_h of the list and of the edit */
    char lb_item[16];
    W16qCursor cursor;
    int destroy_bad;      /* OBS_WND_DESTROY: a visible-region query not 0 with an empty region */
    /* extension D5b: the #MsgBox query (w16q_msgbox) at the box's create, show and destroy */
    int mb_create, mb_show, mb_destroy;
    W16qMsgBox mb;
    /* extension D6f: the first open popup's item 0 and 5 (w16q_menu_item) and its frame at OBS_MENU_OPEN */
    int pop_ok;
    W16qMenuItem pop0, pop5;
    W16Rect pop_frame;
    /* extension D6fS-a: at the first OBS_MENU_OPEN: w16q_menu_saved (1 + its answer), its rectangle, the saved pixels
       other than the screen before the loop (g_snap), other levels' answers; the popup's centre in w16q_wnd_vis (0)
       and in w16q_wnd_vis_skip (1) of the menu's window */
    int saved_ok;
    W16Rect saved_r;
    int saved_diff;
    int saved_other;
    int ov_vis, ov_skip;
} Seen;
static uint8_t g_snap[W16_SCREEN_BASE_W * W16_SCREEN_BASE_H];   /* extension D6fS-a: the screen before the menu loop */
static Seen g_seen;
static int g_trap;
static int g_trap_ret;

static void trap_now(void);

static void on_event(void *ctx, const ObsEvent *e)
{
    (void)ctx;
    if (g_trap != 0) {
        trap_now();
        return;
    }
    if (e->type >= OBS_EVENT_TYPES) {
        return;
    }
    g_seen.n[e->type]++;
    g_seen.last[e->type] = *e;
    if (g_seen.nseq < SEQ_MAX) {
        g_seen.seq_type[g_seen.nseq] = e->type;
        g_seen.seq_hwnd[g_seen.nseq] = e->hwnd;
        g_seen.nseq++;
    }
    switch (e->type) {
    case OBS_WND_CREATE: {
        W16qWnd w;
        g_seen.create_ok = w16q_wnd(e->hwnd, &w);
        memcpy(g_seen.create_cls, w.cls, sizeof g_seen.create_cls);
        if (g_seen.create_ok && strcmp(w.cls, "#MsgBox") == 0) {
            static W16qMsgBox mb;
            g_seen.mb_create = 1 + w16_msgbox_info(e->hwnd, &mb);    /* D5b: 1 = asked, not answered */
        }
        break;
    }
    case OBS_WND_SHOW: {
        W16qWnd w;
        if (w16q_wnd(e->hwnd, &w) && strcmp(w.cls, "#MsgBox") == 0) {
            g_seen.mb_show = 1 + w16q_msgbox(e->hwnd, &g_seen.mb);  /* D5b: 2 = answered */
        }
        break;
    }
    case OBS_DRAW:
        if (e->u.draw->op <= OBS_OP_EXPOSE) {
            g_seen.ndraw[e->u.draw->op]++;
            g_seen.draw[e->u.draw->op] = *e->u.draw;
            if (e->u.draw->op == OBS_OP_TEXTOUT) {
                uint32_t n = e->u.draw->text_len < 63u ? e->u.draw->text_len : 63u;
                n = w16q_read(e->u.draw->text_vptr, g_seen.text, n);
                g_seen.text[n] = '\0';
            }
            g_seen.draw[e->u.draw->op].pts = NULL;
        }
        break;
    case OBS_WND_DESTROY: {
        /* the window is being destroyed and its children are already freed: both region queries
         * answer 0 with an empty region (they would otherwise follow the freed child list) */
        static W16qRgn r;
        int32_t cx = -1;
        int32_t cy = -1;
        if (w16q_wnd_vis(e->hwnd, &r) != 0 || r.n != 0 ||
            w16q_wnd_client_vis(e->hwnd, &cx, &cy, &r) != 0 || r.n != 0 || cx < 0 || cy < 0) {
            g_seen.destroy_bad++;
        }
        if (g_seen.mb.hwnd != 0u && e->hwnd == g_seen.mb.hwnd) {
            static W16qMsgBox mb;
            g_seen.mb_destroy = 1 + w16_msgbox_info(e->hwnd, &mb);   /* D5b: 1 = asked, not answered */
        }
        break;
    }
    case OBS_MENU_OPEN: {
        W16qMenu m;
        g_seen.menu_depth = w16q_menu_state(&m) ? m.depth : -1;
        if (g_seen.menu_depth >= 1 && !g_seen.pop_ok) {       /* extension D6f */
            g_seen.pop_ok = w16q_menu_item(m.lv[1].hmenu, 0, &g_seen.pop0) +
                            w16q_menu_item(m.lv[1].hmenu, 5, &g_seen.pop5);
            g_seen.pop_frame = m.lv[1].frame;
        }
        if (g_seen.menu_depth >= 1 && !g_seen.saved_ok) {     /* extension D6fS-a */
            static W16qRgn r;
            const uint8_t *px = NULL;
            W16Rect sr;
            int32_t x;
            int32_t y;
            int32_t mx = (m.lv[1].frame.l + m.lv[1].frame.r) / 2;
            int32_t my = (m.lv[1].frame.t + m.lv[1].frame.b) / 2;
            int k;
            memset(&sr, 0, sizeof sr);
            g_seen.saved_ok = 1 + w16q_menu_saved(m.depth, &g_seen.saved_r, &px);
            for (y = g_seen.saved_r.t; px != NULL && y < g_seen.saved_r.b; y++) {
                for (x = g_seen.saved_r.l; x < g_seen.saved_r.r; x++) {
                    g_seen.saved_diff += px[(size_t)(y - g_seen.saved_r.t) * (size_t)(g_seen.saved_r.r - g_seen.saved_r.l) +
                                            (size_t)(x - g_seen.saved_r.l)] !=
                                         g_snap[(size_t)y * W16_SCREEN_BASE_W + (size_t)x];
                }
            }
            g_seen.saved_other = w16q_menu_saved(0, &sr, &px) + w16q_menu_saved(m.depth + 1, &sr, &px);
            if (w16q_wnd_vis(e->hwnd, &r) == 0) {
                for (k = 0; k < r.n; k++) {
                    g_seen.ov_vis |= mx >= r.r[k].l && mx < r.r[k].r && my >= r.r[k].t && my < r.r[k].b;
                }
            }
            if (w16q_wnd_vis_skip(e->hwnd, NULL, 0, &r) == 0) {
                for (k = 0; k < r.n; k++) {
                    g_seen.ov_skip |= mx >= r.r[k].l && mx < r.r[k].r && my >= r.r[k].t && my < r.r[k].b;
                }
            }
        }
        break;
    }
    case OBS_CTL_PRESSED: {
        W16qBtn b;
        g_seen.pressed = w16q_btn(e->hwnd, &b) ? b.pressed : -1;
        break;
    }
    case OBS_EDIT:
        (void)w16q_edit(e->hwnd, &g_seen.edit);
        g_seen.edit_ih = w16q_lb_item_h(e->hwnd);
        break;
    case OBS_LB:
        g_seen.lb_n = w16q_lb_count(e->hwnd);
        g_seen.lb_sel = w16q_lb_sel(e->hwnd);
        g_seen.lb_ih = w16q_lb_item_h(e->hwnd);
        (void)w16q_lb_item(e->hwnd, g_seen.lb_sel, g_seen.lb_item, (int)sizeof g_seen.lb_item);
        break;
    case OBS_CURSOR:
        (void)w16q_cursor(&g_seen.cursor);
        break;
    default:
        break;
    }
}

#define PH_MAX 64
typedef struct ProbeRec {
    uint16_t id;
    uint8_t phase;
    uint32_t addr, ra;
    int16_t site;
    int16_t a0, a1;
    uint16_t ax;
    uint32_t dxax;
} ProbeRec;
static ProbeRec g_ph[PH_MAX];
static int g_nph;
static int g_probe_trap;

static void on_probe(void *ctx, const ObsProbe *p)
{
    (void)ctx;
    if (g_probe_trap != 0) {
        g_probe_trap = 0;
        vm_step(0x7FF00104u);                 /* O4: a probe handler may not step */
        return;
    }
    if (g_nph < PH_MAX) {
        ProbeRec *r = &g_ph[g_nph++];
        r->id = p->id;
        r->phase = p->phase;
        r->addr = p->addr;
        r->ra = p->ra;
        r->site = p->site;
        r->a0 = w16q_arg16(p, 0u);
        r->a1 = w16q_arg16(p, 1u);
        r->ax = w16q_ret_ax();
        r->dxax = w16q_ret_dxax();
    }
}

static void listen_all(void)
{
    ObsListener l;
    l.on_event = on_event;
    l.on_probe = on_probe;
    l.ctx = NULL;
    (void)obs_listen(&l);
}

/* ---- synthetic frames ------------------------------------------------------------------------ */
static const FrameDesc FR_T_FAR = {0x7FF00100u, "t_far", 4u, 0u, FR_WIN_FAR, 1u, 0u, 1u,
                                   {FRR_SI, 0, 0, 0}, 4u, 0u};
static const FrameDesc FR_T_NEAR = {0x7FF00200u, "t_near", 4u, 0u, FR_BP, 0u, 0u, 0u,
                                    {0, 0, 0, 0}, 2u, 0u};
static const FrameDesc FR_T_NONE = {0x7FF00300u, "t_none", 4u, 0u, FR_NONE, 1u, 0u, 1u,
                                    {FRR_DI, 0, 0, 0}, 6u, 0u};

/* a call of fd with two argument words (a0 the first), AX/DX set before the exit */
static void call2(const FrameDesc *fd, uint32_t ra, uint16_t a0, uint16_t a1, uint16_t ax,
                  uint16_t dx)
{
    uint16_t sp0 = cpu.sp;
    uint16_t bp0 = cpu.bp;
    uint16_t bp;
    stk_push16(a1);
    stk_push16(a0);
    bp = fr_enter(fd, ra);
    cpu.ax = ax;
    cpu.dx = dx;
    fr_leave(fd, bp);
    cpu.sp = sp0;
    cpu.bp = bp0;
}

static void probe_noop(uint16_t id, uint8_t phase, const FrameDesc *fd, uint32_t ra, uint16_t bp,
                       uint16_t sp)
{
    (void)id;
    (void)phase;
    (void)fd;
    (void)ra;
    (void)bp;
    (void)sp;
}

static uint32_t hash_of(uint32_t a)
{
    return (uint32_t)((a * 2654435761u) >> 21) & 2047u;
}

static void test_table(void)
{
    static uint32_t addr[257];
    static uint8_t ph[257];
    uint32_t i;
    uint32_t coll[4];
    uint32_t nc = 0u;
    uint32_t a;
    static FrameDesc fds[4];              /* static: the checked build's coverage keeps the pointers */
    uint32_t ad[4];
    uint8_t pp[4];
    for (i = 0u; i < 257u; i++) {
        addr[i] = 0x7F100000u + 16u * i;
        ph[i] = VM_PROBE_ENTER;
    }
    CHECK(vm_probe_install(addr, ph, 256u, probe_noop) == 0 && vm_probe_count() == 256u,
          "256 keys installed");
    CHECK(vm_probe_install(addr, ph, 257u, probe_noop) == -1 && vm_probe_count() == 0u,
          "a 257th key refused, the table empty");
    addr[5] = addr[3];
    CHECK(vm_probe_install(addr, ph, 10u, probe_noop) == -1 && vm_probe_count() == 0u,
          "a duplicate key refused, the table empty");
    addr[5] = 0u;
    CHECK(vm_probe_install(addr, ph, 10u, probe_noop) == -1 && vm_probe_count() == 0u,
          "address 0 refused");
    addr[5] = 0x7F100050u;
    CHECK(vm_probe_install(addr, ph, 10u, NULL) == -1 && vm_probe_install(addr, ph, 0u, NULL) == 0 &&
              vm_probe_count() == 0u,
          "keys without a hook refused; an empty table without one accepted");
    /* colliding addresses: three keys and the target last (furthest from its home slot), and a
     * colliding address that is not a key */
    for (a = FR_T_FAR.addr + 1u; nc < 4u && a < FR_T_FAR.addr + 0x10000000u; a++) {
        if (hash_of(a) == hash_of(FR_T_FAR.addr)) {
            coll[nc++] = a;
        }
    }
    CHECK(nc == 4u, "colliding addresses found (%u)", (unsigned)nc);
    if (nc < 4u) {
        return;
    }
    for (i = 0u; i < 3u; i++) {
        fds[i] = FR_T_FAR;
        fds[i].addr = coll[i];
        ad[i] = coll[i];
        pp[i] = VM_PROBE_ENTER | VM_PROBE_EXIT;
    }
    fds[3] = FR_T_FAR;
    fds[3].addr = coll[3];
    ad[3] = FR_T_FAR.addr;
    pp[3] = VM_PROBE_ENTER;
    CHECK(w16q_obs_start(ad, pp, 4u) == 0, "colliding keys installed");
    g_nph = 0;
    for (i = 0u; i < 3u; i++) {
        call2(&fds[i], 0x7FF00010u, 1u, 2u, 0u, 0u);
    }
    call2(&FR_T_FAR, 0x7FF00010u, 1u, 2u, 0u, 0u);
    call2(&fds[3], 0x7FF00010u, 1u, 2u, 0u, 0u);    /* collides, not a key */
    CHECK(g_nph == 7, "3 x enter/exit, 1 enter, nothing for the non-key (%d hits)", g_nph);
    CHECK(g_nph == 7 && g_ph[0].id == 0u && g_ph[1].id == 0u && g_ph[2].id == 1u && g_ph[4].id == 2u &&
              g_ph[6].id == 3u && g_ph[6].phase == OBS_ENTER && g_ph[6].addr == FR_T_FAR.addr,
          "each colliding key found under its own id");
}

static void test_hooks(void)
{
    uint32_t ad[3];
    uint8_t pp[3];
    ObsCallsiteRow rows[2];
    int k;
    int all;
    uint64_t en;
    uint64_t ex;
    ad[0] = FR_T_FAR.addr;
    ad[1] = FR_T_NEAR.addr;
    ad[2] = FR_T_NONE.addr;
    pp[0] = pp[1] = pp[2] = VM_PROBE_ENTER | VM_PROBE_EXIT;
    CHECK(w16q_obs_start(ad, pp, 3u) == 0, "synthetic keys installed");
    g_nph = 0;
    call2(&FR_T_FAR, 0x7FF00010u, 0x1111u, 0x2222u, 0x4321u, 0x8765u);
    CHECK(g_nph == 2 && g_ph[0].phase == OBS_ENTER && g_ph[0].ra == 0x7FF00010u &&
              g_ph[0].a0 == 0x1111 && g_ph[0].a1 == 0x2222 && g_ph[0].site == -1,
          "far BP frame entry: return address, arguments");
    CHECK(g_nph == 2 && g_ph[1].phase == OBS_EXIT && g_ph[1].ra == 0x7FF00010u && g_ph[1].ax == 0x4321u &&
              g_ph[1].dxax == 0x87654321u && g_ph[1].a0 == 0x1111,
          "far BP frame exit: return address, AX, DX:AX, arguments");
    g_nph = 0;
    call2(&FR_T_NEAR, 0x7FF00010u, 0x3333u, 0x4444u, 0x0001u, 0u);
    CHECK(g_nph == 2 && g_ph[0].ra == 0x0010u && g_ph[1].ra == 0x0010u && g_ph[0].a0 == 0x3333 &&
              g_ph[0].a1 == 0x4444 && g_ph[1].a1 == 0x4444,
          "near BP frame: the return address's offset; arguments above a 2-byte return");
    g_nph = 0;
    call2(&FR_T_NONE, 0x7FF00010u, 0x5555u, 0x6666u, 0x0002u, 0u);
    CHECK(g_nph == 2 && g_ph[0].a0 == 0x5555 && g_ph[0].a1 == 0x6666 && g_ph[1].a0 == 0x5555 &&
              g_ph[1].ax == 2u,
          "FR_NONE frame: arguments above the register pushes and the locals, at entry and exit");
    /* the near-callee comparison (draft A 4.2): offsets only */
    rows[0].callee = 0x7FF00200u;
    rows[0].ra = 0x12340010u;
    rows[0].far_ret = 0u;
    rows[0].label = "near";
    rows[1].callee = 0x7FF00300u;
    rows[1].ra = 0x12340010u;
    rows[1].far_ret = 1u;
    rows[1].label = "far";
    CHECK(obs_callsite_in(rows, 2, 0x7FF00200u, 0x0010u) == 0 &&
              obs_callsite_in(rows, 2, 0x7FF00200u, 0x56780010u) == 0 &&
              obs_callsite_in(rows, 2, 0x7FF00300u, 0x0010u) == -1 &&
              obs_callsite_in(rows, 2, 0x7FF00300u, 0x12340010u) == 1 &&
              obs_callsite_in(rows, 2, 0x7FF00300u, 0x12350010u) == -1,
          "obs_callsite_in: near rows compare offsets, far rows the whole address");
    /* the generated tables */
    CHECK(obs_init() == 0 && vm_probe_count() == (uint32_t)OBS_NPROBES && OBS_NPROBES == 235 &&
              OBS_NCALLSITES == 104,   /* extension D6f (O1): 98 + ShowTextDialog@11F0:3B85, @11F0:401A, @1048:0278;
                                          extension D7g: + ShowTextDialog@1170:286F, @1170:29EC;
                                          Amiga/Atari profiles: + 27 keys, FlushInputEvents@1038:0C38 */
          "OBS_PROBES installed: %u keys, %u call sites", (unsigned)vm_probe_count(),
          (unsigned)OBS_NCALLSITES);
    listen_all();
    all = 1;
    for (k = 0; k < OBS_NCALLSITES; k++) {
        if (obs_callsite(OBS_CALLSITES[k].callee, OBS_CALLSITES[k].ra) != k ||
            obs_probe_phases(OBS_CALLSITES[k].callee) == 0u) {
            all = 0;
        }
    }
    CHECK(all, "every OBS_CALLSITES row found by obs_callsite; every callee a key");
    all = 1;
    for (k = 0; k < OBS_NPROBES; k++) {
        if (obs_probe_phases(OBS_PROBES[k].addr) != OBS_PROBES[k].phases ||
            (k > 0 && OBS_PROBES[k - 1].addr >= OBS_PROBES[k].addr)) {
            all = 0;
        }
    }
    CHECK(all && obs_probe_phases(0x7FF00100u) == 0u, "obs_probe_phases of every key; none elsewhere");
    /* a real frame: RandomBelow (11C8:003D, X) left at its newspaper call site 1138:01B8 */
    CHECK(FR_RandomBelow.addr == 0x11C8003Du && obs_probe_phases(FR_RandomBelow.addr) == OBS_EXIT,
          "RandomBelow is a key with the exit phase");
    g_nph = 0;
    call2(&FR_RandomBelow, 0x113801BDu, 6u, 0u, 3u, 0u);
    CHECK(g_nph == 1 && g_ph[0].phase == OBS_EXIT && g_ph[0].id == (uint16_t)OBS_P_RandomBelow &&
              g_ph[0].site >= 0 && OBS_CALLSITES[g_ph[0].site].ra == 0x113801BDu && g_ph[0].ax == 3u,
          "RandomBelow's exit with its call-site row and result");
    obs_probe_hits((uint16_t)OBS_P_RandomBelow, &en, &ex);
    CHECK(en == 0u && ex == 1u, "hit counts: enter %llu exit %llu", (unsigned long long)en,
          (unsigned long long)ex);
    g_nph = 0;
    call2(&FR_RandomBelow, 0x11380123u, 6u, 0u, 3u, 0u);
    CHECK(g_nph == 1 && g_ph[0].site == -1, "an unlisted call site: -1");
}

/* ---- readers ----------------------------------------------------------------------------------- */
static void test_readers(void)
{
    uint16_t h;
    uint16_t blk;
    uint16_t freed;
    uint16_t huge;
    uint8_t buf[8];
    int ok = 1;
    uint32_t bad0;
    uint32_t forb0;
    const W16qDiag *d = w16q_diag();
#if CIV_CHECKED
    VmWriteInfo w0;
    VmWriteInfo w1;
    uint32_t oob0;
#endif
    blk = vm_block_alloc(0x40u, 0x42u, &h);
    freed = vm_block_alloc(0x40u, 0x42u, &h);
    (void)vm_block_free(freed);
    huge = vm_block_alloc(0x18000u, 0x42u, &h);
    mem_wr8(VM_PTR(blk, 0x3Fu), 0xA5u);
    mem_wr8(VM_PTR(huge, 0xFFFEu), 0x11u);
    mem_wr8(VM_PTR(huge, 0xFFFFu), 0x22u);
    mem_wr8(VM_PTR(huge + VM_AHINCR, 0x0000u), 0x33u);
    mem_wr8(VM_PTR(huge + VM_AHINCR, 0x0001u), 0x44u);
    mem_write_bytes(VM_PTR(blk, 0u), "abc", 4u);
#if CIV_CHECKED
    oob0 = vm_oob_count;
    vm_last_write((uint16_t)VM_OFF(VA_g_randSeed), &w0);
#endif
    bad0 = d->bad_reads;
    forb0 = d->forbidden;
    CHECK(w16q_rd8(VM_PTR(blk, 0x3Fu), &ok) == 0xA5u && ok == 1, "a readable byte");
    CHECK(w16q_rd16(VM_PTR(0u, 0x10u), &ok) == 0u && ok == 0, "selector 0");
    CHECK(w16q_rd8(VM_PTR(VM_SEL_DYN_END - 8u, 0u), &ok) == 0u && ok == 0, "a never-allocated selector");
    CHECK(w16q_rd8(VM_PTR(freed, 0u), &ok) == 0u && ok == 0, "a released selector");
    CHECK(w16q_rd8(0x10000000u, &ok) == 0u && ok == 0, "a code selector");
    CHECK(w16q_rd8(VM_PTR(blk, 0x40u), &ok) == 0u && ok == 0 && w16q_rd16(VM_PTR(blk, 0x3Fu), &ok) == 0u &&
              ok == 0,
          "beyond the limit (also a word that straddles it)");
    CHECK(d->bad_reads == bad0 + 6u, "six bad reads counted (%u)", (unsigned)(d->bad_reads - bad0));
    CHECK(w16q_read(VM_PTR(huge, 0xFFFEu), buf, 4u) == 4u && buf[0] == 0x11u && buf[1] == 0x22u &&
              buf[2] == 0x33u && buf[3] == 0x44u,
          "a huge block read across its tiles");
    CHECK(w16q_rd32(VM_PTR(huge, 0xFFFEu), &ok) == 0u && ok == 0, "a word read does not cross tiles");
    CHECK(w16q_rd32(VA_g_randSeed, &ok) == 0u && ok == 0 && d->forbidden == forb0 + 1u,
          "g_randSeed is never read (zero, diagnostic)");
    memset(buf, 0xFF, sizeof buf);
    CHECK(w16q_read(VA_g_randSeed - 2u, buf, 8u) == 8u && buf[2] == 0u && buf[3] == 0u && buf[4] == 0u &&
              buf[5] == 0u && d->forbidden == forb0 + 2u,
          "a block read over g_randSeed: its bytes zero");
    {
        char s[8];
        CHECK(w16q_strn(VM_PTR(blk, 0u), s, sizeof s) == 3u && strcmp(s, "abc") == 0 &&
                  w16q_strn(VM_PTR(blk, 0x3Eu), s, sizeof s) <= 2u,
              "w16q_strn: a string; one that runs into the limit stops there");
    }
    {
        vptr_t base = 0u;
        uint32_t size = 0u;
        CHECK(w16q_block(h, &base, &size) == 1 && base == VM_PTR(huge, 0u) && size == 0x18000u,
              "w16q_block: a handle's base and size");
    }
#if CIV_CHECKED
    vm_last_write((uint16_t)VM_OFF(VA_g_randSeed), &w1);
    CHECK(vm_oob_count == oob0 && w0.steps == w1.steps && w0.site == w1.site && w0.kind == w1.kind &&
              w0.api_after == w1.api_after && w0.api_calls == w1.api_calls,
          "no out-of-range record and no last-writer change from the readers (oob %u/%u)",
          (unsigned)oob0, (unsigned)vm_oob_count);
#endif
    (void)vm_block_free(blk);
    (void)vm_block_free(huge);
}

/* ---- the spin test (draft A 6.4) --------------------------------------------------------------- */
static void spin_run(int with, uint8_t cls[40], uint64_t *dsteps, uint64_t *dus)
{
    uint32_t ad[1];
    uint8_t pp[1];
    uint64_t s0 = vm_steps;
    uint64_t t0 = w16_clock_us();
    uint64_t prev = vm_steps;
    int i;
    int k;
    ad[0] = FR_T_FAR.addr;
    pp[0] = VM_PROBE_ENTER | VM_PROBE_EXIT;
    (void)w16q_obs_start(ad, pp, with ? 1u : 0u);
    for (i = 0; i < 40; i++) {
        for (k = 0; k < (i % 5) * 6; k++) {
            VM_SITE(0x7FF00104u);
        }
        call2(&FR_T_FAR, 0x7FF00010u, 1u, 2u, 0u, 0u);
        if (with) {
            w16_obs_wnd(OBS_WND_TEXT, 0u, 0u);
        }
        (void)w16_GetTickCount();
        cls[i] = (uint8_t)(vm_steps - prev <= W16_SPIN_STEPS);
        prev = vm_steps;
    }
    *dsteps = vm_steps - s0;
    *dus = w16_clock_us() - t0;
}

static void test_spin(void)
{
    uint8_t a[40];
    uint8_t b[40];
    uint64_t sa;
    uint64_t sb;
    uint64_t ua;
    uint64_t ub;
    int n = g_nph;
    spin_run(0, a, &sa, &ua);
    spin_run(1, b, &sb, &ub);
    CHECK(g_nph > n, "the probes fired in the spin loop");
    CHECK(memcmp(a, b, sizeof a) == 0 && sa == sb && ua == ub,
          "spin: every clock query classified as without the observer (steps %llu/%llu, us %llu/%llu)",
          (unsigned long long)sa, (unsigned long long)sb, (unsigned long long)ua, (unsigned long long)ub);
    (void)obs_init();
    listen_all();
}

/* ---- O4 (draft A 6.1) -------------------------------------------------------------------------- */
static void trap_now(void)
{
    int t = g_trap;
    g_trap = 0;
    switch (t) {
    case 1:
        vm_step(0x7FF00104u);
        break;
    case 2:
        (void)w16_queue_post(0u, 0x0400u, 0u, 0u);
        break;
    case 3:
        w16_clock_advance(1u);
        break;
    case 4: {
        W16Rect r = {0, 0, 1, 1};
        w16_screen_dirty(&r);
        break;
    }
    case 5:
        mem_wr8(VM_PTR(VM_SEL_DGROUP, 0x0100u), 1u);
        break;
    case 6:
        (void)w16_CreateSolidBrush(0u);
        break;
    case 7:
        (void)fr_enter(&FR_T_FAR, 0x7FF00010u);
        break;
    case 8:
        cpu.ax = (uint16_t)(cpu.ax ^ 1u);
        break;
    case 9:
        w16_obs_wnd(OBS_WND_TEXT, 0u, 0u);   /* an event inside the guard */
        break;
    case 10:
        g_trap_ret = w16q_obs_start(NULL, NULL, 0u);   /* a new table inside the guard */
        break;
    default:
        break;
    }
}

#if CIV_CHECKED
static int trap_case(int t, const char *want)
{
    jmp_buf jb;
    int before = hh_fault_count;
    uint16_t sp0 = cpu.sp;
    uint16_t bp0 = cpu.bp;
    uint16_t ax0 = cpu.ax;
    g_trap = t;
    hh_fault_jmp = &jb;
    if (setjmp(jb) == 0) {
        w16_obs_wnd(OBS_WND_TEXT, 0u, 0u);
    }
    hh_fault_jmp = NULL;
    w16_obs_reset();
    g_trap = 0;
    cpu.sp = sp0;
    cpu.bp = bp0;
    cpu.ax = ax0;
    return hh_fault_count == before + 1 && hh_fault_kind == VM_FAULT_INTERNAL &&
           strncmp(hh_fault_what, want, strlen(want)) == 0;
}
#endif

static void test_o4(void)
{
#if CIV_CHECKED
    jmp_buf jb;
    int before;
    uint32_t ad[1];
    uint8_t pp[1];
    uint16_t sp0;
    uint16_t bp0;
    uint32_t np;
    CHECK(trap_case(1, "O4: vm_step"), "a listener stepping faults: %s", hh_fault_what);
    CHECK(trap_case(2, "O4: PostMessage"), "a listener posting faults: %s", hh_fault_what);
    CHECK(trap_case(3, "O4: clock advance"), "a listener advancing the clock faults: %s", hh_fault_what);
    CHECK(trap_case(4, "O4: w16_screen_dirty"), "a listener marking damage faults: %s", hh_fault_what);
    CHECK(trap_case(5, "O4: emulated write"), "a listener writing emulated memory faults: %s",
          hh_fault_what);
    CHECK(trap_case(6, "O4: handle allocation"), "a listener allocating a handle faults: %s",
          hh_fault_what);
    CHECK(trap_case(7, "O4: fr_enter"), "a listener entering a frame faults: %s", hh_fault_what);
    CHECK(trap_case(8, "O4 sentinel: cpu"), "a listener changing a register: sentinel: %s", hh_fault_what);
    CHECK(trap_case(9, "O4: observer re-entry"), "an event inside the guard faults: %s", hh_fault_what);
    np = vm_probe_count();
    CHECK(trap_case(10, "O4: w16q_obs_start") && vm_probe_count() == np,
          "a listener installing a table faults, the table unchanged: %s", hh_fault_what);
    CHECK(w16_obs_depth == 0, "the depth is 0 after w16_obs_reset");
    /* a probe handler that steps */
    ad[0] = FR_T_FAR.addr;
    pp[0] = VM_PROBE_ENTER;
    (void)w16q_obs_start(ad, pp, 1u);
    sp0 = cpu.sp;
    bp0 = cpu.bp;
    before = hh_fault_count;
    g_probe_trap = 1;
    hh_fault_jmp = &jb;
    if (setjmp(jb) == 0) {
        (void)fr_enter(&FR_T_FAR, 0x7FF00010u);
    }
    hh_fault_jmp = NULL;
    w16_obs_reset();
    g_probe_trap = 0;
    cpu.sp = sp0;
    cpu.bp = bp0;
    CHECK(hh_fault_count == before + 1 && strncmp(hh_fault_what, "O4: vm_step", 11) == 0,
          "a probe handler stepping faults: %s", hh_fault_what);
    (void)obs_init();
    listen_all();
#else
    /* release: an event inside the guard is dropped and counted */
    uint32_t dropped = w16q_diag()->dropped;
    uint32_t n = g_seen.n[OBS_WND_TEXT];
    uint32_t np = vm_probe_count();
    g_trap = 9;
    w16_obs_wnd(OBS_WND_TEXT, 0u, 0u);
    g_trap = 0;
    CHECK(w16q_diag()->dropped == dropped + 1u && g_seen.n[OBS_WND_TEXT] == n && w16_obs_depth == 0,
          "release: a nested event dropped and counted");
    g_trap_ret = 0;
    g_trap = 10;
    w16_obs_wnd(OBS_WND_TEXT, 0u, 0u);
    g_trap = 0;
    CHECK(g_trap_ret == -1 && vm_probe_count() == np && w16_obs_depth == 0,
          "release: a listener installing a table is refused, the table unchanged");
#endif
}

/* ---- events through the w16 fixtures ---------------------------------------------------------- */
static int32_t obs_wndproc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wp, int32_t lp)
{
    int32_t r;
    (void)ra;
    if (msg == 0x0113u && wp == 9u) {         /* WM_TIMER 9: the loops' watchdog posts Escapes */
        int k;
        (void)w16_KillTimer(hwnd, 9u);
        for (k = 0; k < 4; k++) {
            (void)w16_queue_post_input(0u, 0x0100u, 0x1Bu, 0x00010001u, 0, 0);
            (void)w16_queue_post_input(0u, 0x0101u, 0x1Bu, 0xC0010001u, 0, 0);
        }
        r = 0;
    } else {
        r = w16_DefWindowProc(hwnd, msg, wp, lp);
    }
    cpu.sp = (uint16_t)(cpu.sp + 10u);
    return r;
}

static int16_t obs_dlgproc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wp, int32_t lp)
{
    (void)ra;
    (void)hwnd;
    (void)msg;
    (void)wp;
    (void)lp;
    return 0;
}

static void put_str(uint32_t off, const char *s)
{
    mem_write_bytes(BUF(off), s, (uint32_t)strlen(s) + 1u);
}

static uint16_t reg_class(const char *name, int16_t extra, uint16_t menu)
{
    vptr_t wc = BUF(WC_OFF);
    put_str(CLS_OFF, name);
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 8u), (uint16_t)extra);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr16(fp_add(wc, 16u), 6u);
    if (menu != 0u) {
        mem_wr32(fp_add(wc, 18u), VM_PTR(0u, menu));
    }
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    return w16_RegisterClass(wc);
}

static uint16_t create(const char *cls, const char *text, uint32_t style, int x, int y, int w, int h,
                       uint16_t parent, uint16_t id)
{
    put_str(CLS_OFF, cls);
    put_str(TEXT_OFF, text);
    return w16_CreateWindow(BUF(CLS_OFF), BUF(TEXT_OFF), style, (int16_t)x, (int16_t)y, (int16_t)w,
                            (int16_t)h, parent, id, HINST, 0u);
}

static void pump(void)
{
    int k;
    for (k = 0; k < 400 && w16_PeekMessage(BUF(MSG_OFF), 0u, 0u, 0u, 1u); k++) {
        (void)w16_TranslateMessage(BUF(MSG_OFF));
        (void)w16_DispatchMessage(BUF(MSG_OFF));
    }
}

static void tap(uint16_t vk)
{
    (void)w16_queue_post_input(0u, 0x0100u, vk, 0x00000001u, 0, 0);
    (void)w16_queue_post_input(0u, 0x0101u, vk, 0xC0000001u, 0, 0);
}

static int seq_index(uint16_t type, uint16_t hwnd)
{
    int i;
    for (i = 0; i < g_seen.nseq; i++) {
        if (g_seen.seq_type[i] == type && g_seen.seq_hwnd[i] == hwnd) {
            return i;
        }
    }
    return -1;
}

static int rect_is(const W16Rect *r, int l, int t, int rr, int b)
{
    return r->l == l && r->t == t && r->r == rr && r->b == b;
}

/* extension D6fS-a: (x, y) in the region */
static int rgn_has(const W16qRgn *r, int32_t x, int32_t y)
{
    int k;
    for (k = 0; k < r->n; k++) {
        if (x >= r->r[k].l && x < r->r[k].r && y >= r->r[k].t && y < r->r[k].b) {
            return 1;
        }
    }
    return 0;
}

static int rgn_same(const W16qRgn *a, const W16qRgn *b)
{
    return a->n == b->n && memcmp(a->r, b->r, sizeof a->r[0] * (size_t)a->n) == 0;
}

static void test_events(void)
{
    uint16_t a;
    uint16_t c;
    uint16_t btn;
    uint16_t ed;
    uint16_t lb;
    uint16_t dlg;
    uint16_t hdc;
    uint16_t mdc;
    uint16_t bm;
    uint16_t br;
    uint16_t pal;
    uint16_t cur;
    uint16_t m;
    W16qWnd qw;
    uint32_t i;
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_reset();
    memset(&g_seen, 0, sizeof g_seen);
    (void)reg_class("ObsWnd", 4, 0u);
    (void)reg_class("ObsMenu", 0, 128u);
    (void)reg_class("CIVDIALOG", 0x1E, 0u);
    /* creation, z-order, showing, activation, focus */
    a = create("ObsWnd", "Alpha", S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU, 20, 20, 300, 200, 0u, 0u);
    CHECK(a != 0u && g_seen.n[OBS_WND_CREATE] == 1u && g_seen.last[OBS_WND_CREATE].hwnd == a &&
              g_seen.create_ok == 1 && strcmp(g_seen.create_cls, "ObsWnd") == 0 &&
              (g_seen.last[OBS_WND_CREATE].u.create.style & S_POPUP) != 0u &&
              g_seen.last[OBS_WND_CREATE].u.create.parent == w16q_desktop(),
          "OBS_WND_CREATE: the record queryable, style, parent the desktop");
    CHECK(seq_index(OBS_WND_CREATE, a) >= 0 && seq_index(OBS_WND_ZORDER, a) == seq_index(OBS_WND_CREATE, a) + 1 &&
              g_seen.last[OBS_WND_ZORDER].u.z.after == 0u,
          "OBS_WND_ZORDER at the top right after the creation");
    CHECK(seq_index(OBS_WND_SHOW, a) > seq_index(OBS_WND_ZORDER, a) && seq_index(OBS_WND_ACTIVATE, a) >= 0 &&
              seq_index(OBS_FOCUS, a) >= 0 && g_seen.last[OBS_WND_ACTIVATE].u.act.other == 0u,
          "OBS_WND_SHOW, OBS_WND_ACTIVATE (none before), OBS_FOCUS");
    CHECK(w16q_wnd(a, &qw) == 1 && qw.visible == 1u && qw.shown == 1u && strcmp(qw.text, "Alpha") == 0 &&
              w16q_active() == a && w16q_focus() == a && w16q_wnd_first(w16q_desktop()) == a,
          "w16q_wnd, w16q_active, w16q_focus, w16q_wnd_first");
    c = create("ObsWnd", "Child", S_CHILD | S_VISIBLE, 5, 5, 50, 30, a, 7u);
    CHECK(c != 0u && g_seen.last[OBS_WND_CREATE].hwnd == c && g_seen.last[OBS_WND_CREATE].u.create.parent == a &&
              g_seen.last[OBS_WND_CREATE].u.create.id == 7u && g_seen.last[OBS_WND_ZORDER].hwnd == c &&
              g_seen.last[OBS_WND_ZORDER].u.z.after == 0u,
          "a child: parent, id, linked at the bottom of an empty list");
    {
        int32_t ox1 = 0;
        int32_t oy1 = 0;
        int32_t ox2 = 1;
        int32_t oy2 = 1;
        W16Rgn r1;
        W16qRgn r2;
        int same;
        memset(&r1, 0, sizeof r1);
        memset(&r2, 0, sizeof r2);
        CHECK(w16_wnd_client_vis(c, &ox1, &oy1, &r1) == 0 && w16q_wnd_client_vis(c, &ox2, &oy2, &r2) == 0,
              "client visible regions");
        same = ox1 == ox2 && oy1 == oy2 && r1.n == r2.n && memcmp(r1.r, r2.r, sizeof r1.r[0] * (size_t)r1.n) == 0;
        CHECK(same, "w16q_wnd_client_vis equals w16_wnd_client_vis");
        CHECK(w16q_wnd_vis(a, &r2) == 0 && r2.n >= 1 && w16q_wnd_vis(0x7777u, &r2) == -1,
              "w16q_wnd_vis: a window, an invalid handle");
    }
    /* geometry, text, enabling, showing */
    (void)w16_MoveWindow(a, 10, 10, 320, 210, 1);
    CHECK(g_seen.last[OBS_WND_RECT].hwnd == a && rect_is(&g_seen.last[OBS_WND_RECT].u.rect.new_r, 10, 10, 330, 220) &&
              rect_is(&g_seen.last[OBS_WND_RECT].u.rect.old_r, 20, 20, 320, 220) &&
              g_seen.last[OBS_WND_RECT].u.rect.moved == 1u && g_seen.last[OBS_WND_RECT].u.rect.sized == 1u,
          "OBS_WND_RECT: old and new rectangles, moved and sized");
    put_str(TEXT_OFF, "Beta");
    w16_SetWindowText(a, BUF(TEXT_OFF));
    CHECK(g_seen.last[OBS_WND_TEXT].hwnd == a && w16q_wnd(a, &qw) == 1 && strcmp(qw.text, "Beta") == 0,
          "OBS_WND_TEXT");
    (void)w16_EnableWindow(c, 0);
    CHECK(g_seen.last[OBS_WND_ENABLE].hwnd == c && g_seen.last[OBS_WND_ENABLE].u.ctl.state == 0u,
          "OBS_WND_ENABLE: disabled");
    (void)w16_EnableWindow(c, 1);
    CHECK(g_seen.last[OBS_WND_ENABLE].u.ctl.state == 1u, "OBS_WND_ENABLE: enabled");
    (void)w16_ShowWindow(c, 0);
    CHECK(g_seen.last[OBS_WND_HIDE].hwnd == c, "OBS_WND_HIDE");
    (void)w16_ShowWindow(c, 5);
    CHECK(g_seen.last[OBS_WND_SHOW].hwnd == c, "OBS_WND_SHOW");
    /* drawing on the screen */
    hdc = w16_GetDC(a);
    br = w16_CreateSolidBrush(0x0000FFu);
    {
        W16Rect r = {1, 2, 11, 12};
        uint32_t nd = g_seen.n[OBS_SCREEN_DAMAGE];
        uint32_t nf = g_seen.ndraw[OBS_OP_FILLRECT];
        const ObsDraw *o = &g_seen.draw[OBS_OP_FILLRECT];
        w16_rect_write(BUF(RECT_OFF), &r);
        (void)w16_FillRect(hdc, BUF(RECT_OFF), br);
        CHECK(g_seen.ndraw[OBS_OP_FILLRECT] == nf + 1u && o->hdc == hdc && o->screen == 1u &&
                  o->hbrush == br && rect_is(&o->rect, 1, 2, 11, 12),
              "OBS_DRAW FILLRECT: DC, screen, brush, rectangle (n %u hdc %04X/%04X screen %u)",
              (unsigned)(g_seen.ndraw[OBS_OP_FILLRECT] - nf), (unsigned)o->hdc, (unsigned)hdc,
              (unsigned)o->screen);
        CHECK(!w16_rect_empty(&o->changed) && g_seen.last[OBS_DRAW].hwnd == a &&
                  g_seen.n[OBS_SCREEN_DAMAGE] > nd,
              "OBS_DRAW FILLRECT: the changed area, the window, OBS_SCREEN_DAMAGE");
    }
    put_str(TEXT_OFF, "Hello");
    (void)w16_TextOut(hdc, 4, 4, BUF(TEXT_OFF), 5);
    CHECK(g_seen.ndraw[OBS_OP_TEXTOUT] == 1u && g_seen.draw[OBS_OP_TEXTOUT].text_len == 5u &&
              strcmp(g_seen.text, "Hello") == 0 && g_seen.draw[OBS_OP_TEXTOUT].x == 4,
          "OBS_DRAW TEXTOUT: the text bytes readable in the callback");
    (void)w16_ReleaseDC(a, hdc);
    /* bitmaps */
    bm = w16_CreateBitmap(8, 8, 1u, 8u, 0u);
    CHECK(g_seen.last[OBS_BITMAP].u.bmp.op == OBS_BMP_CREATE && g_seen.last[OBS_BITMAP].u.bmp.hbmp == bm &&
              g_seen.last[OBS_BITMAP].u.bmp.w == 8 && g_seen.last[OBS_BITMAP].u.bmp.bpp == 8u,
          "OBS_BITMAP create");
    mdc = w16_CreateCompatibleDC(0u);
    (void)w16_SelectObject(mdc, bm);
    {
        W16Rect r = {0, 0, 4, 4};
        w16_rect_write(BUF(RECT_OFF), &r);
        (void)w16_FillRect(mdc, BUF(RECT_OFF), br);
    }
    CHECK(g_seen.draw[OBS_OP_FILLRECT].screen == 0u && g_seen.draw[OBS_OP_FILLRECT].hbmp == bm &&
              g_seen.last[OBS_BITMAP].u.bmp.op == OBS_BMP_DAMAGE && g_seen.last[OBS_BITMAP].u.bmp.hbmp == bm &&
              rect_is(&g_seen.last[OBS_BITMAP].u.bmp.r, 0, 0, 4, 4),
          "drawing on a memory bitmap: OBS_DRAW with the bitmap, OBS_BITMAP damage");
    (void)w16_DeleteDC(mdc);
    (void)w16_DeleteObject(bm);
    CHECK(g_seen.last[OBS_BITMAP].u.bmp.op == OBS_BMP_DELETE && g_seen.last[OBS_BITMAP].u.bmp.hbmp == bm,
          "OBS_BITMAP delete");
    (void)w16_DeleteObject(br);
    /* palettes: two PC_RESERVED entries realized, then animated */
    mem_wr16(BUF(PAL_OFF), 0x300u);
    mem_wr16(BUF(PAL_OFF + 2u), 2u);
    mem_wr32(BUF(PAL_OFF + 4u), 0x01123456u);
    mem_wr32(BUF(PAL_OFF + 8u), 0x01654321u);
    pal = w16_CreatePalette(BUF(PAL_OFF));
    CHECK(g_seen.last[OBS_PAL_SET].u.pal.hpal == pal && g_seen.last[OBS_PAL_SET].u.pal.count == 2u,
          "OBS_PAL_SET");
    hdc = w16_GetDC(a);
    (void)w16_SelectPalette(hdc, pal, 0);
    CHECK(g_seen.last[OBS_PAL_SELECT].u.pal.hpal == pal && g_seen.last[OBS_PAL_SELECT].u.pal.hdc == hdc,
          "OBS_PAL_SELECT");
    (void)w16_RealizePalette(hdc);
    CHECK(g_seen.n[OBS_PAL_REALIZE] == 1u && g_seen.last[OBS_PAL_REALIZE].u.pal.count == 2u,
          "OBS_PAL_REALIZE: two physical entries changed");
    mem_wr32(BUF(PAL_OFF + 4u), 0x01ABCDEFu);
    w16_AnimatePalette(pal, 0u, 1u, BUF(PAL_OFF + 4u));
    CHECK(g_seen.last[OBS_PAL_ANIMATE].u.pal.hpal == pal && g_seen.last[OBS_PAL_ANIMATE].u.pal.count == 1u &&
              g_seen.last[OBS_PAL_ANIMATE].u.pal.moved == 1u,
          "OBS_PAL_ANIMATE with moved");
    (void)w16_ReleaseDC(a, hdc);
    /* the cursor, sounds */
    cur = w16_LoadCursor(0u, VM_PTR(0u, 32512u));
    (void)w16_SetCursor(cur);
    CHECK(g_seen.last[OBS_CURSOR].u.cursor.hcur == cur && g_seen.cursor.handle == cur &&
              g_seen.cursor.hinst == 0u && g_seen.cursor.id == 32512u,
          "OBS_CURSOR with w16q_cursor's handle, module and id");
    (void)w16_sndPlaySound(0u, 0u);
    w16_MessageBeep(0xFFFFu);
    CHECK(g_seen.n[OBS_SOUND] == 1u && g_seen.n[OBS_BEEP] == 1u, "OBS_SOUND, OBS_BEEP");
    /* a push button, an EDIT, a list box */
    btn = create("BUTTON", "OK", S_CHILD | S_VISIBLE, 100, 10, 60, 20, a, 1u);
    (void)w16_SendMessage(btn, 0x0403u, 1u, 0);          /* BM_SETSTATE */
    CHECK(g_seen.last[OBS_CTL_PRESSED].hwnd == btn && g_seen.last[OBS_CTL_PRESSED].u.ctl.state == 1u &&
              g_seen.pressed == 1 && g_seen.ndraw[OBS_OP_CTL_PAINT] >= 1u &&
              g_seen.draw[OBS_OP_CTL_PAINT].hdc != 0u,
          "OBS_CTL_PRESSED with w16q_btn; the button's OBS_DRAW CTL_PAINT");
    ed = create("EDIT", "abc", S_CHILD | S_VISIBLE, 100, 40, 80, 16, a, 2u);
    (void)w16_SendMessage(ed, 0x0401u, 0u, (int32_t)0xFFFF0000u);   /* EM_SETSEL(0, -1) */
    CHECK(g_seen.last[OBS_EDIT].hwnd == ed && g_seen.last[OBS_EDIT].u.edit.what == OBS_EDIT_SEL &&
              g_seen.edit.anchor == 0u && g_seen.edit.caret == 3u && g_seen.edit.len == 3u &&
              strcmp(g_seen.edit.text, "abc") == 0,
          "OBS_EDIT selection with w16q_edit");
    put_str(TEXT_OFF, "xy");
    w16_SetWindowText(ed, BUF(TEXT_OFF));
    CHECK(g_seen.last[OBS_EDIT].u.edit.what == OBS_EDIT_TEXT && strcmp(g_seen.edit.text, "xy") == 0,
          "OBS_EDIT text");
    lb = create("LISTBOX", "", S_CHILD | S_VISIBLE, 100, 60, 80, 60, a, 3u);
    put_str(TEXT_OFF, "x");
    (void)w16_SendMessage(lb, 0x0401u, 0u, (int32_t)BUF(TEXT_OFF));   /* LB_ADDSTRING */
    put_str(TEXT_OFF, "y");
    (void)w16_SendMessage(lb, 0x0401u, 0u, (int32_t)BUF(TEXT_OFF));
    CHECK(g_seen.last[OBS_LB].u.lb.op == OBS_LB_INSERT && g_seen.last[OBS_LB].u.lb.index == 1 &&
              g_seen.lb_n == 2,
          "OBS_LB insert");
    (void)w16_SendMessage(lb, 0x0407u, 1u, 0);           /* LB_SETCURSEL */
    CHECK(g_seen.last[OBS_LB].u.lb.op == OBS_LB_SELECT && g_seen.lb_sel == 1 && strcmp(g_seen.lb_item, "y") == 0,
          "OBS_LB select with w16q_lb_*");
    CHECK(g_seen.lb_ih == w16_font_height(w16_font_system_face()) && g_seen.lb_ih > 0 && g_seen.edit_ih == 0,
          "w16q_lb_item_h: the list's row (the system font's height), 0 for an edit: %d %d", g_seen.lb_ih,
          g_seen.edit_ih);
    (void)w16_SendMessage(lb, 0x0403u, 0u, 0);           /* LB_DELETESTRING */
    CHECK(g_seen.last[OBS_LB].u.lb.op == OBS_LB_DELETE && g_seen.lb_n == 1, "OBS_LB delete");
    (void)w16_SendMessage(lb, 0x0405u, 0u, 0);           /* LB_RESETCONTENT */
    CHECK(g_seen.last[OBS_LB].u.lb.op == OBS_LB_RESET && g_seen.lb_n == 0, "OBS_LB reset");
    CHECK(g_seen.n[OBS_CTL_CHECK] == 0u, "no OBS_CTL_CHECK (no w16 button keeps a check state)");
    /* a dialog */
    dlg = w16_CreateDialog(HINST, (vptr_t)129u, a, DLG_CODE);
    CHECK(dlg != 0u && g_seen.last[OBS_DLG_CREATE].hwnd == dlg &&
              g_seen.last[OBS_DLG_CREATE].u.create.tmpl == 129u &&
              g_seen.last[OBS_DLG_CREATE].u.create.parent == a,
          "OBS_DLG_CREATE: template 129, owner");
    (void)w16_DestroyWindow(dlg);
    /* the keyboard move loop: Right, Return */
    pump();
    (void)w16_SetFocus(a);
    tap(0x27u);
    tap(0x0Du);
    (void)w16_SetTimer(a, 9u, 2000u, 0u);
    (void)w16_send(a, 0x0112u, 0xF010u, 0u);             /* WM_SYSCOMMAND(SC_MOVE) */
    (void)w16_KillTimer(a, 9u);
    CHECK(g_seen.n[OBS_SYS_TRACK] == 2u && g_seen.last[OBS_SYS_TRACK].u.menu.item == 0 &&
              g_seen.ndraw[OBS_OP_NC_PAINT] >= 2u,
          "OBS_SYS_TRACK start and end, the outline as NC_PAINT");
    /* menu tracking: Alt, Down, Escape, Escape */
    m = create("ObsMenu", "Menu", S_POPUP | S_VISIBLE, 0, 0, 400, 300, 0u, 0u);
    pump();
    {
        int32_t sw = 0;
        int32_t sh = 0;
        const uint8_t *scr = w16q_screen(&sw, &sh);    /* extension D6fS-a: the screen before the loop */
        if (scr != NULL && sw == W16_SCREEN_BASE_W && sh == W16_SCREEN_BASE_H) {
            memcpy(g_snap, scr, sizeof g_snap);
        }
    }
    (void)w16_SetTimer(m, 9u, 2000u, 0u);
    (void)w16_queue_post_input(0u, 0x0100u, 0x12u, 0x00380001u, 0, 0);
    (void)w16_queue_post_input(0u, 0x0101u, 0x12u, 0xC0380001u, 0, 0);
    tap(0x28u);
    tap(0x1Bu);
    tap(0x1Bu);
    pump();
    (void)w16_KillTimer(m, 9u);
    CHECK(g_seen.n[OBS_MENU_TRACK] == 2u && g_seen.last[OBS_MENU_TRACK].u.menu.item == 0 &&
              g_seen.last[OBS_MENU_TRACK].u.menu.hmenu == w16_GetMenu(m),
          "OBS_MENU_TRACK start and end (%u)", (unsigned)g_seen.n[OBS_MENU_TRACK]);
    CHECK(g_seen.n[OBS_MENU_OPEN] >= 1u && g_seen.last[OBS_MENU_OPEN].u.menu.level == 1u &&
              g_seen.menu_depth == 1 && g_seen.n[OBS_MENU_HILITE] >= 2u && g_seen.n[OBS_MENU_CLOSE] >= 1u &&
              g_seen.ndraw[OBS_OP_MENU_PAINT] >= 1u,
          "OBS_MENU_OPEN (w16q_menu_state depth 1), HILITE, CLOSE, MENU_PAINT");
    {
        W16qMenu after;
        CHECK(w16q_menu_state(&after) == 0 && after.depth == 0, "no menu loop afterwards");
    }
    /* extension D6f (draft A 5.1, 5.2): w16q_menu_item and w16q_menu_bar on the game's MENU 128 */
    {
        W16Rect bar;
        W16Rect items[16];
        uint16_t hm = 0u;
        uint16_t file;
        W16qMenuItem it;
        int nb = w16q_menu_bar(m, &hm, &bar, items, 16);
        CHECK(nb == 8 && hm == w16_GetMenu(m) && bar.l < bar.r && items[0].l == bar.l && items[1].l == items[0].r,
              "w16q_menu_bar: 8 titles from the bar's left (%d)", nb);
        CHECK(w16q_menu_item(hm, 0, &it) == 1 && strcmp(it.text, "File") == 0 && strcmp(it.raw, "&File") == 0 &&
                  it.mnemonic == 0 && (it.flags & 0x10u) != 0u && it.has_rect && it.rect.l == items[0].l &&
                  it.rect.r == items[0].r,
              "w16q_menu_item: the bar's File (display text, mnemonic 0, MF_POPUP, its title rectangle)");
        file = it.id;
        CHECK(w16q_menu_item(hm, 5, &it) == 1 && strcmp(it.text, "Civilopedia") == 0 && it.mnemonic == 6 &&
                  it.has_rect && it.rect.l == items[5].l,
              "w16q_menu_item: Civilo&pedia's mnemonic index 6 (%d)", it.mnemonic);
        CHECK(w16q_menu_item(file, 0, &it) == 1 && it.id == 101u && strcmp(it.text, "Save Game") == 0 &&
                  strcmp(it.raw, "&Save Game\tCtrl+S") == 0 && !it.has_rect,
              "w16q_menu_item: File's Save Game (id 101, the text cut at the tab), no rectangle with the popup closed");
        CHECK(w16q_menu_item(file, 1, &it) == 1 && (it.flags & 0x800u) != 0u && it.text[0] == '\0' &&
                  w16q_menu_item(file, 99, &it) == 0 && w16q_menu_item(0x7FFEu, 0, &it) == 0,
              "w16q_menu_item: a separator; no item 99; no such menu");
        CHECK(g_seen.pop_ok == 2 && g_seen.pop0.id == 101u && g_seen.pop0.has_rect &&
                  g_seen.pop0.rect.l > g_seen.pop_frame.l && g_seen.pop0.rect.t > g_seen.pop_frame.t &&
                  g_seen.pop0.rect.r < g_seen.pop_frame.r && g_seen.pop5.has_rect &&
                  (g_seen.pop5.flags & 0x10u) != 0u && g_seen.pop5.rect.t > g_seen.pop0.rect.b,
              "w16q_menu_item at OBS_MENU_OPEN: the open popup's item rows inside its frame (D6f)");
        CHECK(w16q_menu_bar(a, &hm, &bar, items, 16) == 0 && hm == 0u, "w16q_menu_bar: a window without a menu bar");
    }
    /* extension D6fS-a: the hidden windows' queries */
    {
        static W16qRgn r1;
        static W16qRgn r2;
        W16Rect all = {0, 0, W16_SCREEN_BASE_W, W16_SCREEN_BASE_H};
        W16Rect off = {450, 350, 460, 360};
        W16Rect sr;
        const uint8_t *px = NULL;
        int32_t ox1 = 0;
        int32_t oy1 = 0;
        int32_t ox2 = 1;
        int32_t oy2 = 1;
        int32_t px1;
        int32_t py1;
        CHECK(g_seen.saved_ok == 2 && g_seen.saved_r.l == g_seen.pop_frame.l && g_seen.saved_r.t == g_seen.pop_frame.t &&
                  g_seen.saved_r.r == g_seen.pop_frame.r + 2 && g_seen.saved_r.b == g_seen.pop_frame.b + 2 &&
                  g_seen.saved_diff == 0 && g_seen.saved_other == 0,
              "w16q_menu_saved at OBS_MENU_OPEN: the popup's frame with its shadow, the screen's pixels from before the "
              "loop (%d differ); no level 0 or depth + 1", g_seen.saved_diff);
        CHECK(w16q_menu_saved(1, &sr, &px) == 0, "w16q_menu_saved: no menu loop, nothing");
        CHECK(g_seen.ov_vis == 0 && g_seen.ov_skip == 1,
              "at OBS_MENU_OPEN the popup's centre is out of w16q_wnd_vis and in w16q_wnd_vis_skip (no overlay)");
        CHECK(w16q_wnd(c, &qw) == 1, "the child");
        px1 = qw.wr.l + 1;
        py1 = qw.wr.t + 1;
        CHECK(w16q_wnd_vis(c, &r1) == 0 && !rgn_has(&r1, px1, py1) && w16q_wnd_vis_skip(c, NULL, 0, &r2) == 0 &&
                  rgn_same(&r1, &r2),
              "the child under the menu's window: not visible there; nothing skipped: w16q_wnd_vis's region");
        CHECK(w16q_wnd_vis_skip(c, &m, 1, &r2) == 0 && rgn_has(&r2, px1, py1),
              "the menu's window skipped: the child visible there");
        CHECK(w16q_wnd_client_vis(c, &ox1, &oy1, &r1) == 0 && w16q_wnd_client_vis_skip(c, NULL, 0, &ox2, &oy2, &r2) == 0 &&
                  ox1 == ox2 && oy1 == oy2 && rgn_same(&r1, &r2) &&
                  w16q_wnd_client_vis_skip(c, &m, 1, &ox2, &oy2, &r2) == 0 && ox1 == ox2 && oy1 == oy2 &&
                  rgn_has(&r2, qw.cr.l + 1, qw.cr.t + 1),
              "w16q_wnd_client_vis_skip: nothing skipped as w16q_wnd_client_vis; skipped: the client visible, the same "
              "origin");
        CHECK(w16q_wnd_vis_skip(0x7777u, NULL, 0, &r2) == -1 && r2.n == 0 &&
                  w16q_wnd_client_vis_skip(0x7777u, NULL, 0, &ox2, &oy2, &r2) == -1,
              "an invalid handle: -1, the region cleared");
        pump();
        CHECK(w16q_upd_pending(&all) == 0 && w16q_upd_pending(NULL) == 0, "w16q_upd_pending: none after the pump");
        w16_InvalidateRect(m, 0u, 1);
        CHECK(w16q_upd_pending(&all) == 1 && w16q_upd_pending(&off) == 0,
              "a window invalidated: pending over it, not off it");
        pump();
        CHECK(w16q_upd_pending(&all) == 0, "painted: none");
    }
    /* destruction */
    i = g_seen.n[OBS_WND_DESTROY];
    (void)w16_DestroyWindow(a);
    CHECK(g_seen.n[OBS_WND_DESTROY] == i + 5u && seq_index(OBS_WND_DESTROY, c) < seq_index(OBS_WND_DESTROY, a),
          "OBS_WND_DESTROY for the window and its four children, children first (%u)",
          (unsigned)(g_seen.n[OBS_WND_DESTROY] - i));
    CHECK(g_seen.destroy_bad == 0, "at OBS_WND_DESTROY the region queries give an empty region (%d)",
          g_seen.destroy_bad);
    (void)w16_DestroyWindow(m);
    /* the screen size */
    w16_set_screen_size(800, 600);
    CHECK(g_seen.last[OBS_SCREEN_SIZE].u.screen.w == 800 && g_seen.last[OBS_SCREEN_SIZE].u.screen.h == 600 &&
              g_seen.ndraw[OBS_OP_EXPOSE] >= 1u,
          "OBS_SCREEN_SIZE and the desktop's OBS_DRAW EXPOSE");
    w16_set_screen_size(W16_SCREEN_BASE_W, W16_SCREEN_BASE_H);
    /* every emitted type seen at least once (CTL_CHECK has no site) */
    {
        int t;
        int missing = 0;
        for (t = 1; t < OBS_EVENT_TYPES; t++) {
            if (t != OBS_CTL_CHECK && g_seen.n[t] == 0u) {
                printf("  event type %d not seen\n", t);
                missing++;
            }
        }
        CHECK(missing == 0, "every emitted event type delivered");
    }
    {
        int op;
        int missing = 0;
        for (op = OBS_OP_FILLRECT; op <= OBS_OP_EXPOSE; op++) {
            if (g_seen.ndraw[op] == 0u && op != OBS_OP_FRAMERECT && op != OBS_OP_LINE &&
                op != OBS_OP_POLYLINE && op != OBS_OP_POLYGON && op != OBS_OP_SETPIXEL &&
                op != OBS_OP_BITBLT && op != OBS_OP_DRAWTEXT) {
                printf("  draw op %d not seen\n", op);
                missing++;
            }
        }
        CHECK(missing == 0, "the fixtures' drawing operations delivered");
    }
}

/* the drawing operations not reached above (FrameRect, LineTo, Polyline, Polygon, SetPixel,
 * BitBlt, DrawText) on a memory DC */
/* extension D5b (draft A 5.2, A-B3): w16q_msgbox against w16's own MessageBox (MB_YESNO, MB_ICONQUESTION,
 * MB_DEFBUTTON2, two text lines): not answered at the box's OBS_WND_CREATE, the complete record at its
 * OBS_WND_SHOW (lines, origin, icon, each button's id, window and label, the default), not answered at its
 * OBS_WND_DESTROY; 0 for a window that is no box.  A queued Return chooses the default button (No). */
static void test_msgbox_query(void)
{
    uint16_t a;
    int16_t r;
    W16qMsgBox q;
    W16qWnd w;
    const W16qMsgBox *m = &g_seen.mb;
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_reset();
    memset(&g_seen, 0, sizeof g_seen);
    (void)reg_class("ObsWnd", 4, 0u);
    a = create("ObsWnd", "Owner", S_POPUP | S_VISIBLE | S_CAPTION | S_SYSMENU, 20, 20, 300, 200, 0u, 0u);
    CHECK(a != 0u && w16q_msgbox(a, &q) == 0 && q.hwnd == 0u, "w16q_msgbox: 0 for a window that is no box");
    put_str(TEXT_OFF, "First line\nSecond line");
    put_str(TITLE_OFF, "Title");
    tap(0x0Du);
    r = w16_MessageBox(a, BUF(TEXT_OFF), BUF(TITLE_OFF), 0x0124u);
    CHECK(r == 7 && g_seen.mb_create == 1 && g_seen.mb_show == 2 && g_seen.mb_destroy == 1,
          "w16q_msgbox: not at the box's create, answered at its show, not at its destroy (result %d; %d %d %d)",
          (int)r, g_seen.mb_create, g_seen.mb_show, g_seen.mb_destroy);
    CHECK(m->hwnd != 0u && m->nlines == 2 && strcmp(m->line[0], "First line") == 0 &&
              strcmp(m->line[1], "Second line") == 0 && m->icon == 0x20 && m->text_x > 0 && m->text_y > 0,
          "w16q_msgbox: the laid-out lines, the icon and the text origin");
    CHECK(m->nbtn == 2 && m->def == 1 && m->btn[0].id == 6 && strcmp(m->btn[0].label, "Yes") == 0 &&
              m->btn[1].id == 7 && strcmp(m->btn[1].label, "No") == 0 && m->btn[0].hwnd != 0u &&
              m->btn[1].hwnd != 0u && m->btn[0].hwnd != m->btn[1].hwnd,
          "w16q_msgbox: the buttons (ids, labels, windows) and the default's index");
    CHECK(w16q_msgbox(m->hwnd, &q) == 0 && !w16q_wnd(m->hwnd, &w), "w16q_msgbox: 0 after the box is gone");
    (void)w16_DestroyWindow(a);
}

static void test_draw_ops(void)
{
    uint16_t mdc = w16_CreateCompatibleDC(0u);
    uint16_t bm = w16_CreateBitmap(32, 32, 1u, 8u, 0u);
    uint16_t src = w16_CreateCompatibleDC(0u);
    uint16_t bm2 = w16_CreateBitmap(8, 8, 1u, 8u, 0u);
    uint16_t br = w16_CreateSolidBrush(0x00FF00u);
    W16Rect r = {2, 2, 20, 20};
    int k;
    memset(&g_seen, 0, sizeof g_seen);
    (void)w16_SelectObject(mdc, bm);
    (void)w16_SelectObject(src, bm2);
    w16_rect_write(BUF(RECT_OFF), &r);
    (void)w16_FrameRect(mdc, BUF(RECT_OFF), br);
    (void)w16_MoveTo(mdc, 1, 1);
    (void)w16_LineTo(mdc, 10, 5);
    for (k = 0; k < 3; k++) {
        mem_wr16(BUF(TEXT_OFF + 4u * (uint32_t)k), (uint16_t)(3 * k));
        mem_wr16(BUF(TEXT_OFF + 4u * (uint32_t)k + 2u), (uint16_t)(2 * k + 1));
    }
    (void)w16_Polyline(mdc, BUF(TEXT_OFF), 3);
    (void)w16_Polygon(mdc, BUF(TEXT_OFF), 3);
    (void)w16_SetPixel(mdc, 7, 8, 0x0000FFu);
    (void)w16_BitBlt(mdc, 3, 4, 8, 8, src, 0, 0, 0x00CC0020u);
    put_str(0x300u, "Text");
    (void)w16_DrawText(mdc, BUF(0x300u), 4, BUF(RECT_OFF), 0u);
    CHECK(g_seen.ndraw[OBS_OP_FRAMERECT] == 1u && rect_is(&g_seen.draw[OBS_OP_FRAMERECT].rect, 2, 2, 20, 20),
          "OBS_DRAW FRAMERECT");
    CHECK(g_seen.ndraw[OBS_OP_LINE] == 1u && rect_is(&g_seen.draw[OBS_OP_LINE].rect, 1, 1, 10, 5) &&
              g_seen.draw[OBS_OP_LINE].x == 10 && g_seen.draw[OBS_OP_LINE].y == 5,
          "OBS_DRAW LINE from the current position");
    CHECK(g_seen.ndraw[OBS_OP_POLYLINE] == 1u && g_seen.draw[OBS_OP_POLYLINE].npts == 3u &&
              g_seen.ndraw[OBS_OP_POLYGON] == 1u && g_seen.draw[OBS_OP_POLYGON].npts == 3u,
          "OBS_DRAW POLYLINE, POLYGON with their points");
    CHECK(g_seen.ndraw[OBS_OP_SETPIXEL] == 1u && g_seen.draw[OBS_OP_SETPIXEL].x == 7 &&
              g_seen.draw[OBS_OP_SETPIXEL].y == 8,
          "OBS_DRAW SETPIXEL");
    CHECK(g_seen.ndraw[OBS_OP_BITBLT] == 1u && g_seen.draw[OBS_OP_BITBLT].src_hdc == src &&
              g_seen.draw[OBS_OP_BITBLT].src_hbmp == bm2 && g_seen.draw[OBS_OP_BITBLT].src_screen == 0u &&
              g_seen.draw[OBS_OP_BITBLT].rop == 0x00CC0020u && g_seen.draw[OBS_OP_BITBLT].hbmp == bm &&
              rect_is(&g_seen.draw[OBS_OP_BITBLT].rect, 3, 4, 11, 12),
          "OBS_DRAW BITBLT: source DC and bitmap, ROP, destination");
    CHECK(g_seen.ndraw[OBS_OP_DRAWTEXT] == 1u && g_seen.draw[OBS_OP_DRAWTEXT].text_len == 4u &&
              rect_is(&g_seen.draw[OBS_OP_DRAWTEXT].rect, 2, 2, 20, 20),
          "OBS_DRAW DRAWTEXT");
    (void)w16_DrawText(mdc, BUF(0x300u), 4, BUF(RECT_OFF), 0x0400u);   /* DT_CALCRECT */
    CHECK(g_seen.ndraw[OBS_OP_DRAWTEXT] == 1u, "DT_CALCRECT draws nothing: no event");
    (void)w16_DeleteDC(mdc);
    (void)w16_DeleteDC(src);
    (void)w16_DeleteObject(bm);
    (void)w16_DeleteObject(bm2);
    (void)w16_DeleteObject(br);
}

/* ---- the cost (Open A5) ------------------------------------------------------------------------ */
static double now_ns(void)
{
    struct timespec ts;
    (void)timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

static void noop_event(void *ctx, const ObsEvent *e)
{
    (void)ctx;
    (void)e;
}

static void cost_frames(const FrameDesc *fd, uint32_t n, double *ns)
{
    uint32_t i;
    double t0 = now_ns();
    for (i = 0u; i < n; i++) {
        uint16_t bp = fr_enter(fd, 0x7FF00010u);
        fr_leave(fd, bp);
    }
    *ns = (now_ns() - t0) / (double)n;
}

static void test_cost(void)
{
    const uint32_t n = 2000000u;
    uint32_t i;
    double ev0;
    double ev1;
    double fr_none;
    double fr_miss;
    double fr_hit;
    double t0;
    uint32_t ad[1];
    uint8_t pp[1];
    ObsListener l;
    uint16_t sp0 = cpu.sp;
    uint16_t bp0 = cpu.bp;
    (void)obs_init();                         /* no listener */
    t0 = now_ns();
    for (i = 0u; i < n; i++) {
        w16_obs_wnd(OBS_WND_TEXT, 0u, 0u);
    }
    ev0 = (now_ns() - t0) / (double)n;
    l.on_event = noop_event;
    l.on_probe = NULL;
    l.ctx = NULL;
    (void)obs_listen(&l);
    t0 = now_ns();
    for (i = 0u; i < n; i++) {
        w16_obs_wnd(OBS_WND_TEXT, 0u, 0u);
    }
    ev1 = (now_ns() - t0) / (double)n;
    (void)w16q_obs_start(ad, pp, 0u);         /* no table */
    cost_frames(&FR_T_NEAR, n, &fr_none);
    (void)obs_init();                         /* the 235 keys; FR_T_NEAR is not one */
    cost_frames(&FR_T_NEAR, n, &fr_miss);
    ad[0] = FR_T_NEAR.addr;
    pp[0] = VM_PROBE_ENTER | VM_PROBE_EXIT;
    (void)w16q_obs_start(ad, pp, 1u);         /* a key, both phases, no probe listener */
    cost_frames(&FR_T_NEAR, n, &fr_hit);
    cpu.sp = sp0;
    cpu.bp = bp0;
    printf("OBS_COST %s event_ns %.1f event_listener_ns %.1f frame_ns %.1f frame_table_miss_ns %.1f "
           "frame_probe_hit_ns %.1f (2 hooks)\n",
#if CIV_CHECKED
           "checked",
#else
           "release",
#endif
           ev0, ev1, fr_none, fr_miss, fr_hit);
    CHECK(ev1 < 2000.0 && fr_hit < 5000.0, "the cost is bounded (sanity only)");
    (void)obs_init();
}

#endif /* CIV_OBSERVER */

/* MODERN-44 (audit F5): the verify comparisons of the observers' exact skips (observe.h): counted per kind, a
 * disagreement marked due (the tick's X line), out-of-range kinds ignored, a reset clears; with the observer compiled
 * in or out */
static void test_verify(void)
{
    uint64_t n = 9u, d = 9u;
    int k;
    obs_verify_reset();
    for (k = 1; k < OBS_VFY_KINDS; k++) {
        obs_verify_counts(k, &n, &d);
        CHECK(n == 0u && d == 0u, "verify: kind %d starts at 0 comparisons", k);
    }
    CHECK(!obs_verify_due(), "verify: nothing due after the reset");
    obs_verify_note(OBS_VFY_CURSOR, 0);
    obs_verify_note(OBS_VFY_CURSOR, 0);
    obs_verify_note(OBS_VFY_RESKIN, 0);
    obs_verify_counts(OBS_VFY_CURSOR, &n, &d);
    CHECK(n == 2u && d == 0u && !obs_verify_due(), "verify: 2 agreeing comparisons, nothing due");
    obs_verify_note(OBS_VFY_WOVER, 1);
    obs_verify_counts(OBS_VFY_WOVER, &n, &d);
    CHECK(n == 1u && d == 1u && obs_verify_due(), "verify: a disagreement counted and due");
    obs_verify_flush();                       /* pspeed off: no line; the counts stay, nothing due */
    obs_verify_counts(OBS_VFY_RESKIN, &n, &d);
    CHECK(n == 1u && d == 0u && !obs_verify_due(), "verify: the flush keeps the counts, nothing due after it");
    obs_verify_note(0, 1);
    obs_verify_note(OBS_VFY_KINDS, 1);
    obs_verify_counts(OBS_VFY_KINDS, &n, &d);
    CHECK(n == 0u && d == 0u && !obs_verify_due(), "verify: kinds outside 1..3 ignored");
    obs_verify_reset();
    obs_verify_counts(OBS_VFY_WOVER, &n, &d);
    CHECK(n == 0u && d == 0u && !obs_verify_due(), "verify: the reset clears");
}

int main(int argc, char **argv)
{
#if CIV_OBSERVER
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint16_t h;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 3) {
        fprintf(stderr, "usage: test_observer <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &data, &size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return 1;
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        printf("FAIL: NE load\n");
        free(data);
        return 1;
    }
    g_sel = vm_block_alloc(0x400u, 0x40u, &h);
    disp_clear_test();
    if (disp_register_test(PROC_CODE, DC_WNDPROC, 10u, "obs_wndproc", (DispFnGeneric)obs_wndproc) != 0 ||
        disp_register_test(DLG_CODE, DC_DLGPROC, 10u, "obs_dlgproc", (DispFnGeneric)obs_dlgproc) != 0) {
        printf("FAIL: cannot register the test procedures\n");
        return 1;
    }
    cpu.bp = 0xC000u;
    CHECK(obs_init() == 0, "obs_init");
    listen_all();
    test_table();
    test_hooks();
    test_readers();
    test_spin();
    test_o4();
    test_events();
    test_msgbox_query();
    test_draw_ops();
    test_cost();
    test_verify();                            /* MODERN-44 */
    disp_clear_test();
    vm_shutdown();
    free(data);
    printf("test_observer: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
#else
    (void)argc;
    (void)argv;
    CHECK(1, "observer compiled out");
    test_verify();                            /* MODERN-44 */
    printf("test_observer: PASS (%d checks, %d failures; CIV_OBSERVER 0: the observer is compiled out)\n",
           g_checks, g_fail);
    return 0;
#endif
}
