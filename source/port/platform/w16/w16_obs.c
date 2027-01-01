/*
 * w16_obs.c - the observer's side of the Win16 emulation: the guard and its sentinel, the probe
 * hook, event delivery, the tick and the read-only query API (see w16_obs.h; extension prompt
 * 5.2 O1..O4, O7; claude/port/docs/verify/ext-d1-draft-A.md 3..7).  Portable C.
 *
 * Every function here only reads the emulation.  The queries reach w16's records through the
 * modules' non-faulting getters (hpool-checked lookups: w16_dc, w16_obj_kind, w16_wnd_*, the
 * accessors under CIV_OBSERVER in user_wnd.c, user_ctl.c, user_listbox.c, user_menutrack.c,
 * user_cursor.c) and emulated memory through vm_seg and the segment's host bytes, never through
 * mem_rd* (which would fault) or vm_resolve (which records checked writes).  tests/harness/obs_lint.py
 * checks the getters against its reviewed list.
 */
#include <string.h>

#include "civ_layout.h"
#include "clock.h"
#include "queue.h"
#include "user.h"
#include "w16_api.h"                    /* MODERN-30: w16_GetWindowWord (w16q_wnd_word) */
#include "w16_obs.h"

#if CIV_OBSERVER

int w16_obs_depth;

static W16qDiag g_diag;
static uint16_t g_cur_probe = 0xFFFFu;    /* the probe id whose handler runs, for diagnostics */

/* ---- the guard (draft A 6.1) ----------------------------------------------------------------- */
#if CIV_CHECKED
typedef struct Sentinel {
    int in;
    uint32_t id;
    uint64_t steps;
    uint32_t site;
    VmCpu regs;
    uint64_t clock_us;
    uint32_t queued;
    uint64_t allocs;
    uint64_t writes;
} Sentinel;
static Sentinel g_sent;

static void o4_fault(const char *head, const char *what, uint32_t id)
{
    static char msg[96];
    size_t k = strlen(head);
    size_t n = strlen(what);
    if (k + n + 1u > sizeof msg) {
        n = sizeof msg - k - 1u;
    }
    memcpy(msg, head, k);
    memcpy(msg + k, what, n);
    msg[k + n] = '\0';
    vm_fault(VM_FAULT_INTERNAL, id, msg);
}

void w16_obs_forbidden(const char *what)
{
    o4_fault("O4: ", what, g_sent.id);
}
#endif

int w16_obs_begin(int in, uint32_t id)
{
    if (w16_obs_depth != 0) {
#if CIV_CHECKED
        o4_fault("O4: ", in == W16_OBS_IN_PROBE ? "probe re-entry" : "observer re-entry", id);
#endif
        g_diag.dropped++;
        return 0;
    }
    w16_obs_depth = 1;
#if CIV_CHECKED
    g_sent.in = in;
    g_sent.id = id;
    g_sent.steps = vm_steps;
    g_sent.site = vm_site;
    g_sent.regs = cpu;
    g_sent.clock_us = w16_clock_us();
    g_sent.queued = w16_queue_input_count();
    g_sent.allocs = vm_obs_allocs;
    g_sent.writes = vm_obs_writes;
#else
    (void)in;
    (void)id;
#endif
    return 1;
}

void w16_obs_end(void)
{
#if CIV_CHECKED
    const char *what = NULL;
    if (vm_steps != g_sent.steps) {
        what = "vm_steps";
    } else if (vm_site != g_sent.site) {
        what = "vm_site";
    } else if (memcmp(&cpu, &g_sent.regs, sizeof cpu) != 0) {
        what = "cpu";
    } else if (w16_clock_us() != g_sent.clock_us) {
        what = "clock";
    } else if (w16_queue_input_count() != g_sent.queued) {
        what = "queue";
    } else if (vm_obs_allocs != g_sent.allocs) {
        what = "handle or selector allocation";
    } else if (vm_obs_writes != g_sent.writes) {
        what = "emulated write";
    }
    if (what != NULL) {
        o4_fault("O4 sentinel: ", what, ((uint32_t)g_sent.in << 16) | (g_sent.id & 0xFFFFu));
    }
#endif
    w16_obs_depth = 0;
}

void w16_obs_reset(void)
{
    w16_obs_depth = 0;
    g_cur_probe = 0xFFFFu;
}

void w16_obs_rgn_overflow(void)
{
    g_diag.rgn_overflows++;
}

/* ---- the probe hook (draft A 4.2) ------------------------------------------------------------ */
/* where the first argument word lies once the frame is complete: BP frames bp + 2 + the return
 * address; FR_NONE frames above the register pushes, the locals and the return address */
static uint32_t obs_arg_base(const FrameDesc *fd, uint16_t bp, uint16_t sp)
{
    uint32_t ret = fd->far_ret ? 4u : 2u;
    uint32_t off;
    if (fd->kind == FR_NONE) {
        off = (uint32_t)sp + 2u * fd->nregs + fd->locals + ret;
    } else {
        off = (uint32_t)bp + 2u + ret;
    }
    return SS_PTR((uint16_t)(off & 0xFFFFu));
}

static void probe_hook(uint16_t id, uint8_t phase, const FrameDesc *fd, uint32_t ra, uint16_t bp,
                       uint16_t sp)
{
    ObsProbe p;
    p.id = id;
    p.phase = phase;
    p.far_ret = fd->far_ret;
    p.addr = fd->addr;
    p.ra = ra;
    p.site = -1;
    p.t_us = w16_clock_us();
    p.arg_base = obs_arg_base(fd, bp, sp);
    g_cur_probe = id;
    obs_probe(&p);
    g_cur_probe = 0xFFFFu;
}

int w16q_obs_start(const uint32_t *addr, const uint8_t *phases, uint32_t n)
{
    if (w16_obs_depth != 0) {
        /* inside a listener, probe handler or tick: the table never changes during a run (4.1),
         * and a reset here would end the guard early */
        W16_OBS_FORBID("w16q_obs_start");
        return -1;
    }
    w16_obs_reset();
    memset(&g_diag, 0, sizeof g_diag);
    return vm_probe_install(addr, phases, n, probe_hook);
}

/* ---- events (draft A 3.3) -------------------------------------------------------------------- */
void w16_obs_event(ObsEvent *e)
{
    e->t_us = w16_clock_us();
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_EVENT, e->type)) {
        obs_event(e);
        W16_OBS_GUARD_END();
    }
}

static void ev_init(ObsEvent *e, uint16_t type, uint16_t hwnd)
{
    memset(e, 0, sizeof *e);
    e->type = type;
    e->hwnd = hwnd;
}

void w16_obs_wnd(uint16_t type, uint16_t hwnd, uint16_t other)
{
    ObsEvent e;
    ev_init(&e, type, hwnd);
    if (type == OBS_WND_ENABLE) {
        e.u.ctl.state = other;
    } else {
        e.u.act.other = other;
    }
    w16_obs_event(&e);
}

void w16_obs_create(uint16_t type, uint16_t hwnd, uint32_t style, uint32_t exstyle, uint16_t parent,
                    uint16_t id, uint16_t tmpl, uint32_t tmpl_name)
{
    ObsEvent e;
    ev_init(&e, type, hwnd);
    e.u.create.style = style;
    e.u.create.exstyle = exstyle;
    e.u.create.parent = parent;
    e.u.create.id = id;
    e.u.create.tmpl = tmpl;
    e.u.create.tmpl_name = tmpl_name;
    w16_obs_event(&e);
}

void w16_obs_rect(uint16_t hwnd, const W16Rect *old_r, const W16Rect *new_r)
{
    ObsEvent e;
    ev_init(&e, OBS_WND_RECT, hwnd);
    e.u.rect.old_r = *old_r;
    e.u.rect.new_r = *new_r;
    e.u.rect.moved = (uint8_t)(old_r->l != new_r->l || old_r->t != new_r->t);
    e.u.rect.sized = (uint8_t)(old_r->r - old_r->l != new_r->r - new_r->l ||
                               old_r->b - old_r->t != new_r->b - new_r->t);
    w16_obs_event(&e);
}

void w16_obs_zorder(uint16_t hwnd, uint16_t after)
{
    ObsEvent e;
    ev_init(&e, OBS_WND_ZORDER, hwnd);
    e.u.z.after = after;
    w16_obs_event(&e);
}

void w16_obs_ctl(uint16_t type, uint16_t hwnd, uint16_t state)
{
    ObsEvent e;
    ev_init(&e, type, hwnd);
    e.u.ctl.state = state;
    w16_obs_event(&e);
}

void w16_obs_lb(uint16_t hwnd, uint16_t op, int16_t index)
{
    ObsEvent e;
    ev_init(&e, OBS_LB, hwnd);
    e.u.lb.op = op;
    e.u.lb.index = index;
    w16_obs_event(&e);
}

void w16_obs_edit(uint16_t hwnd, uint16_t what)
{
    ObsEvent e;
    ev_init(&e, OBS_EDIT, hwnd);
    e.u.edit.what = what;
    w16_obs_event(&e);
}

void w16_obs_menu(uint16_t type, uint16_t hwnd, uint16_t hmenu, uint8_t level, int16_t item,
                  const W16Rect *r)
{
    ObsEvent e;
    ev_init(&e, type, hwnd);
    e.u.menu.hmenu = hmenu;
    e.u.menu.level = level;
    e.u.menu.item = item;
    if (r != NULL) {
        e.u.menu.r = *r;
    }
    w16_obs_event(&e);
}

void w16_obs_damage(const W16Rect *r)
{
    ObsEvent e;
    ev_init(&e, OBS_SCREEN_DAMAGE, 0u);
    e.u.rect.new_r = *r;
    e.u.rect.old_r = *r;
    w16_obs_event(&e);
}

void w16_obs_bitmap(uint16_t op, uint16_t hbmp, uint16_t hdc, const W16Rect *r)
{
    ObsEvent e;
    const W16Obj *o = w16_obj_kind(hbmp, GO_BITMAP);
    ev_init(&e, OBS_BITMAP, 0u);
    e.u.bmp.hbmp = hbmp;
    e.u.bmp.op = op;
    e.u.bmp.hdc = hdc;
    if (o != NULL) {
        e.u.bmp.w = o->u.bmp.w;
        e.u.bmp.h = o->u.bmp.h;
        e.u.bmp.bpp = o->u.bmp.bpp;
    }
    if (r != NULL) {
        e.u.bmp.r = *r;
    } else if (o != NULL) {
        e.u.bmp.r.r = o->u.bmp.w;
        e.u.bmp.r.b = o->u.bmp.h;
    }
    w16_obs_event(&e);
}

void w16_obs_pal(uint16_t type, uint16_t hpal, uint16_t start, uint16_t count, uint16_t hdc,
                 uint8_t moved, uint16_t hwnd)
{
    ObsEvent e;
    ev_init(&e, type, hwnd);
    e.u.pal.hpal = hpal;
    e.u.pal.start = start;
    e.u.pal.count = count;
    e.u.pal.hdc = hdc;
    e.u.pal.moved = moved;
    w16_obs_event(&e);
}

void w16_obs_cursor(uint16_t hcur, uint16_t prev)
{
    ObsEvent e;
    ev_init(&e, OBS_CURSOR, 0u);
    e.u.cursor.hcur = hcur;
    e.u.cursor.prev = prev;
    w16_obs_event(&e);
}

void w16_obs_sound(uint16_t type, uint32_t name_vptr, uint16_t flags)
{
    ObsEvent e;
    ev_init(&e, type, 0u);
    e.u.sound.name_vptr = name_vptr;
    e.u.sound.flags = flags;
    w16_obs_event(&e);
}

void w16_obs_screen(int32_t w, int32_t h)
{
    ObsEvent e;
    ev_init(&e, OBS_SCREEN_SIZE, 0u);
    e.u.screen.w = w;
    e.u.screen.h = h;
    w16_obs_event(&e);
}

void w16_obs_draw_init(ObsDraw *o, uint16_t op, uint16_t hdc, const W16Target *t,
                       const W16Rect *changed)
{
    memset(o, 0, sizeof *o);
    o->op = op;
    o->hdc = hdc;
    o->screen = 1u;
    o->rop2 = 13u;                        /* R2_COPYPEN: w16 has no SetROP2 */
    if (t != NULL) {
        o->screen = (uint8_t)(t->screen != 0);
        if (t->dc != NULL) {
            const W16Dc *dc = t->dc;
            o->hbmp = dc->kind == DCK_MEMORY ? dc->bitmap : 0u;
            o->text_rgb = dc->text_color;
            o->bk_rgb = dc->bk_color;
            o->bk_mode = (uint16_t)dc->bk_mode;
            o->align = dc->align;
            o->hfont = dc->font;
            o->hbrush = dc->brush;
            o->hpen = dc->pen;
        }
    }
    if (changed != NULL) {
        o->changed = *changed;
    }
}

void w16_obs_draw(const ObsDraw *o)
{
    ObsEvent e;
    const W16Dc *dc = o->hdc != 0u ? w16_dc(o->hdc) : NULL;
    ev_init(&e, OBS_DRAW, dc != NULL ? dc->hwnd : 0u);
    e.u.draw = o;
    w16_obs_event(&e);
}

/* a control's own drawing names the control */
void w16_obs_draw_wnd(const ObsDraw *o, uint16_t hwnd)
{
    ObsEvent e;
    ev_init(&e, OBS_DRAW, hwnd);
    e.u.draw = o;
    w16_obs_event(&e);
}

static int16_t clamp16(int32_t v)
{
    return (int16_t)(v < -32768 ? -32768 : (v > 32767 ? 32767 : v));
}

void w16_obs_rect32(W16Rect *r, int32_t l, int32_t t, int32_t rr, int32_t b)
{
    r->l = clamp16(l);
    r->t = clamp16(t);
    r->r = clamp16(rr);
    r->b = clamp16(b);
}

/* ---- the tick (draft A 7.1) ------------------------------------------------------------------ */
void w16_obs_tick(void)
{
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_TICK, 0u)) {
        obs_tick();
        W16_OBS_GUARD_END();
    }
}

/* ---- readers (draft A 5.1, 5.3) --------------------------------------------------------------- */
static void diag_note(uint32_t *counter, vptr_t p)
{
    (*counter)++;
    g_diag.last[g_diag.nlast % W16Q_DIAG_LAST].p = p;
    g_diag.last[g_diag.nlast % W16Q_DIAG_LAST].probe = g_cur_probe;
    g_diag.nlast++;
}

/* the host bytes of [p, p + n) when the emulation could read them without a fault (n >= 1, within
 * one selector), else NULL; SCRATCH is readable (vm_resolve's checks, without the fault) */
static const uint8_t *host_bytes(vptr_t p, uint32_t n)
{
    uint16_t sel = VM_SEL(p);
    const VmSeg *s;
    if (sel == 0u) {
        return NULL;
    }
    s = vm_seg(sel);
    if (s == NULL || s->kind == VM_SEG_FREE || s->kind == VM_SEG_FREED || s->kind == VM_SEG_CODE ||
        s->base == NULL || (uint32_t)VM_OFF(p) + n - 1u > s->limit) {
        return NULL;
    }
    return s->base + VM_OFF(p);
}

/* 1 when [p, p + n) meets g_randSeed (O4: never read) */
static int forbidden(vptr_t p, uint32_t n)
{
    uint32_t lo = VA_g_randSeed;
    uint32_t hi = VA_g_randSeed + SZ_g_randSeed;
    return VM_SEL(p) == VM_SEL(lo) && (uint32_t)VM_OFF(p) < VM_OFF(hi) &&
           (uint32_t)VM_OFF(p) + n > VM_OFF(lo);
}

static const uint8_t *checked_bytes(vptr_t p, uint32_t n, int *ok)
{
    const uint8_t *b;
    if (forbidden(p, n)) {
        diag_note(&g_diag.forbidden, p);
        b = NULL;
    } else {
        b = host_bytes(p, n);
        if (b == NULL) {
            diag_note(&g_diag.bad_reads, p);
        }
    }
    if (ok != NULL) {
        *ok = b != NULL;
    }
    return b;
}

uint64_t w16q_now_us(void)
{
    return w16_clock_us();
}

int w16q_obs_inside(void)
{
    return w16_obs_depth != 0;
}

uint8_t w16q_rd8(vptr_t p, int *ok)
{
    const uint8_t *b = checked_bytes(p, 1u, ok);
    return b != NULL ? b[0] : 0u;
}

uint16_t w16q_rd16(vptr_t p, int *ok)
{
    const uint8_t *b = checked_bytes(p, 2u, ok);
    return b != NULL ? (uint16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8)) : 0u;
}

uint32_t w16q_rd32(vptr_t p, int *ok)
{
    const uint8_t *b = checked_bytes(p, 4u, ok);
    return b != NULL ? ((uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) |
                        ((uint32_t)b[3] << 24))
                     : 0u;
}

const uint8_t *w16q_span(vptr_t p, uint32_t n)
{
    return n != 0u && !forbidden(p, n) ? host_bytes(p, n) : NULL;
}

uint32_t w16q_read(vptr_t p, void *dst, uint32_t n)
{
    uint8_t *d = (uint8_t *)dst;
    uint32_t got = 0u;
    while (got < n) {
        uint16_t sel = VM_SEL(p);
        uint32_t off = VM_OFF(p);
        const VmSeg *s = sel != 0u ? vm_seg(sel) : NULL;
        uint32_t k;
        uint32_t i;
        int hit = 0;
        if (s == NULL || s->kind == VM_SEG_FREE || s->kind == VM_SEG_FREED || s->kind == VM_SEG_CODE ||
            s->base == NULL || off > s->limit) {
            diag_note(&g_diag.bad_reads, p);
            break;
        }
        k = s->limit + 1u - off;               /* to the end of this tile */
        if (k > n - got) {
            k = n - got;
        }
        if (!forbidden(p, k)) {
            /* MODERN-37: no byte of [off, off + k) meets g_randSeed (forbidden of the span, within the tile: the
             * bytewise test of each is 0), so the bytes as they are, in one copy */
            memcpy(d + got, s->base + off, k);
        } else {
            for (i = 0u; i < k; i++) {
                if (forbidden(fp_add(p, i), 1u)) {
                    d[got + i] = 0u;
                    hit = 1;
                } else {
                    d[got + i] = s->base[off + i];
                }
            }
        }
        if (hit) {
            diag_note(&g_diag.forbidden, p);
        }
        got += k;
        if (got < n) {
            /* the tile ended: the next tile of the same huge block (VM_AHINCR selectors on), else
             * the end of the readable range */
            if (s->kind != VM_SEG_BLOCK || s->limit != 0xFFFFu ||
                (uint32_t)(sel - s->first_sel) / VM_AHINCR + 1u >= s->ntiles) {
                break;
            }
            p = VM_PTR(sel + VM_AHINCR, 0u);
        }
    }
    return got;
}

uint32_t w16q_strn(vptr_t p, char *dst, uint32_t max)
{
    uint32_t n = 0u;
    if (max == 0u) {
        return 0u;
    }
    while (n + 1u < max) {
        int ok = 0;
        uint8_t c = w16q_rd8(fp_add(p, n), &ok);
        if (!ok || c == 0u) {
            break;
        }
        dst[n++] = (char)c;
    }
    dst[n] = '\0';
    return n;
}

uint32_t w16q_arg_base(const ObsProbe *c)
{
    return c->arg_base;
}

int16_t w16q_arg16(const ObsProbe *c, unsigned i)
{
    return vm_s16(w16q_rd16(fp_add(c->arg_base, 2u * (uint32_t)i), NULL));
}

uint32_t w16q_arg32(const ObsProbe *c, unsigned i)
{
    return w16q_rd32(fp_add(c->arg_base, 2u * (uint32_t)i), NULL);
}

vptr_t w16q_argptr(const ObsProbe *c, unsigned i)
{
    return (vptr_t)w16q_arg32(c, i);
}

uint16_t w16q_ret_ax(void)
{
    return cpu.ax;
}

uint32_t w16q_ret_dxax(void)
{
    return ((uint32_t)cpu.dx << 16) | cpu.ax;
}

int w16q_block(uint16_t hglobal, vptr_t *base, uint32_t *size)
{
    uint16_t sel = vm_handle_to_sel(hglobal);
    const VmSeg *s = sel != 0u ? vm_seg(sel) : NULL;
    if (s == NULL) {
        diag_note(&g_diag.bad_handles, hglobal);
        return 0;
    }
    *base = VM_PTR(sel, 0u);
    *size = s->block_size;
    return 1;
}

/* ---- windows ---------------------------------------------------------------------------------- */
int w16q_wnd(uint16_t h, W16qWnd *out)
{
    if (!w16_wnd_info(h, out)) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    return 1;
}

uint16_t w16q_wnd_first(uint16_t parent)
{
    return w16_wnd_first_child(parent);
}

uint16_t w16q_wnd_next(uint16_t h)
{
    return w16_wnd_next(h);
}

uint16_t w16q_active(void)
{
    return w16_wnd_active();
}

uint16_t w16q_focus(void)
{
    return w16_wnd_focus();
}

uint16_t w16q_capture(void)
{
    return w16_wnd_capture();
}

uint16_t w16q_desktop(void)
{
    return w16_wnd_desktop();
}

int w16q_wnd_vis(uint16_t h, W16qRgn *out)
{
    if (w16_wnd_vis(h, out) != 0) {
        diag_note(&g_diag.bad_handles, h);
        rgn_clear(out);
        return -1;
    }
    return 0;
}

int w16q_wnd_client_vis(uint16_t h, int32_t *cx, int32_t *cy, W16qRgn *out)
{
    if (w16_wnd_client_vis_obs(h, cx, cy, out) != 0) {
        diag_note(&g_diag.bad_handles, h);
        rgn_clear(out);
        return -1;
    }
    return 0;
}

/* ---- controls ---------------------------------------------------------------------------------- */
int w16q_btn(uint16_t h, W16qBtn *out)
{
    if (!w16_btn_info(h, out)) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    return 1;
}

int w16q_edit(uint16_t h, W16qEdit *out)
{
    if (!w16_edit_info(h, out)) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    return 1;
}

int w16q_edit_point(uint16_t h, uint16_t index, int16_t *x, int16_t *y)
{
    /* An offscreen byte has no usable click point; this is not a bad handle. */
    return w16_edit_point(h, index, x, y);
}

/* extension D5b (draft A 5.2, A-B3): the open #MsgBox's record, as w16q_btn */
int w16q_msgbox(uint16_t h, W16qMsgBox *out)
{
    if (!w16_msgbox_info(h, out)) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    return 1;
}

int w16q_lb_count(uint16_t h)
{
    int n;
    int sel;
    int top;
    if (!w16_lb_info(h, &n, &sel, &top)) {
        diag_note(&g_diag.bad_handles, h);
        return -1;
    }
    return n;
}

int w16q_lb_item(uint16_t h, int i, char *buf, int max)
{
    const char *s = w16_lb_text(h, i);
    int n;
    if (s == NULL || max < 1) {
        if (s == NULL) {
            diag_note(&g_diag.bad_handles, h);
        }
        if (max >= 1) {
            buf[0] = '\0';
        }
        return -1;
    }
    n = (int)strlen(s);
    if (n > max - 1) {
        n = max - 1;
    }
    memcpy(buf, s, (size_t)n);
    buf[n] = '\0';
    return n;
}

int w16q_lb_sel(uint16_t h)
{
    int n;
    int sel;
    int top;
    if (!w16_lb_info(h, &n, &sel, &top)) {
        diag_note(&g_diag.bad_handles, h);
        return -1;
    }
    return sel;
}

int w16q_lb_top(uint16_t h)
{
    int n;
    int sel;
    int top;
    if (!w16_lb_info(h, &n, &sel, &top)) {
        diag_note(&g_diag.bad_handles, h);
        return -1;
    }
    return top;
}

int w16q_lb_item_h(uint16_t h)
{
    int ih = w16_lb_item_h(h);
    if (ih <= 0) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    return ih;
}

/* MODERN-30: a window's extra word at byte offset off (GetWindowWord with off >= 0, read only) */
int w16q_wnd_word(uint16_t h, int16_t off, uint16_t *out)
{
    W16qWnd q;
    *out = 0u;
    if (off < 0 || !w16_wnd_info(h, &q)) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    *out = w16_GetWindowWord(h, off);
    return 1;
}

/* MODERN-30: the pointer's screen position as the queue last took it (w16_queue_cursor, read only) */
void w16q_cursor_pos(int32_t *x, int32_t *y)
{
    int16_t cx = 0;
    int16_t cy = 0;
    w16_queue_cursor(&cx, &cy);
    *x = cx;
    *y = cy;
}

int w16q_menu_state(W16qMenu *out)
{
    return w16_menu_track_info(out);
}

/* ---- extension D6f: the menus (draft A 5.1, 5.2) ------------------------------------------------------- */
#define MENU_BYPOS 0x0400u                /* MF_BYPOSITION (user_menu.c) */
#define MENU_BAR_MAX 48                   /* user_menu.c MAX_ITEMS */

int w16q_menu_item(uint16_t hmenu, int pos, W16qMenuItem *out)
{
    const char *raw;
    int fl;
    int32_t id;
    int mn = -1;
    size_t n;
    uint16_t h;
    memset(out, 0, sizeof *out);
    out->mnemonic = -1;
    if (w16_menu_count(hmenu) < 0) {
        diag_note(&g_diag.bad_handles, hmenu);
        return 0;
    }
    if (pos < 0 || pos >= w16_menu_count(hmenu)) {
        return 0;
    }
    raw = w16_menu_item_text(hmenu, (uint16_t)pos, MENU_BYPOS);
    fl = w16_menu_item_flags(hmenu, (uint16_t)pos, MENU_BYPOS);
    id = w16_menu_item_id(hmenu, (uint16_t)pos);
    if (raw == NULL || fl < 0 || id < 0) {
        return 0;
    }
    out->flags = (uint16_t)fl;
    out->id = (uint16_t)id;
    n = strlen(raw);
    if (n > sizeof out->raw - 1u) {
        n = sizeof out->raw - 1u;
    }
    memcpy(out->raw, raw, n);
    (void)w16_menu_display(out->raw, out->text, (int)sizeof out->text, &mn);
    out->mnemonic = (int16_t)mn;
    if (w16_menu_track_item(hmenu, pos, &out->rect)) {
        out->has_rect = 1u;                       /* an item of a popup open in the menu loop */
        return 1;
    }
    for (h = w16_wnd_first_child(w16_wnd_desktop()); h != 0u; h = w16_wnd_next(h)) {
        W16qWnd w;
        if (w16_wnd_info(h, &w) && w.menu == hmenu) {
            W16Rect bar;
            W16Rect items[MENU_BAR_MAX];
            if (w16_wnd_menu_bar(h, &bar, items, MENU_BAR_MAX) > pos) {
                out->rect = items[pos];           /* a title of a shown top-level window's menu bar */
                out->has_rect = 1u;
            }
            break;
        }
    }
    return 1;
}

int w16q_menu_bar(uint16_t hwnd, uint16_t *hmenu, W16Rect *bar, W16Rect *items, int max)
{
    W16qWnd w;
    int n;
    *hmenu = 0u;
    memset(bar, 0, sizeof *bar);
    if (!w16_wnd_info(hwnd, &w)) {
        diag_note(&g_diag.bad_handles, hwnd);
        return 0;
    }
    if (w.menu == 0u || max <= 0) {
        return 0;
    }
    n = w16_wnd_menu_bar(hwnd, bar, items, max);
    if (n > 0) {
        *hmenu = w.menu;
    }
    return n;
}
/* ---- end of extension D6f ---- */

/* ---- extension D6fS-a: the hidden windows' queries (w16_obs.h) -------------------------------------------------- */
int w16q_wnd_vis_skip(uint16_t h, const uint16_t *skip, int nskip, W16qRgn *out)
{
    int32_t cx = 0;
    int32_t cy = 0;
    if (w16_wnd_vis_skip(h, 0, skip, nskip, &cx, &cy, out) != 0) {
        diag_note(&g_diag.bad_handles, h);
        rgn_clear(out);
        return -1;
    }
    return 0;
}

int w16q_wnd_client_vis_skip(uint16_t h, const uint16_t *skip, int nskip, int32_t *cx, int32_t *cy, W16qRgn *out)
{
    if (w16_wnd_vis_skip(h, 1, skip, nskip, cx, cy, out) != 0) {
        diag_note(&g_diag.bad_handles, h);
        rgn_clear(out);
        return -1;
    }
    return 0;
}

int w16q_upd_pending(const W16Rect *r)
{
    return r != NULL && w16_wnd_upd_pending(r);
}

int w16q_menu_saved(int level, W16Rect *rect, const uint8_t **px)
{
    return w16_menu_track_saved(level, rect, px);
}
/* ---- end of extension D6fS-a ---- */

/* ---- GDI ---------------------------------------------------------------------------------------- */
int w16q_dc(uint16_t hdc, W16qDc *out)
{
    const W16Dc *dc = w16_dc(hdc);
    if (dc == NULL) {
        diag_note(&g_diag.bad_handles, hdc);
        return 0;
    }
    out->kind = dc->kind;
    out->painting = dc->painting;
    out->hwnd = dc->hwnd;
    out->pen = dc->pen;
    out->brush = dc->brush;
    out->font = dc->font;
    out->bitmap = dc->bitmap;
    out->palette = dc->palette;
    out->text_rgb = dc->text_color;
    out->bk_rgb = dc->bk_color;
    out->bk_mode = dc->bk_mode;
    out->poly_mode = dc->poly_mode;
    out->align = dc->align;
    out->cur_x = dc->cur_x;
    out->cur_y = dc->cur_y;
    return 1;
}

int w16q_bitmap(uint16_t h, W16qBitmap *out)
{
    const W16Obj *o = w16_obj_kind(h, GO_BITMAP);
    if (o == NULL) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    out->w = o->u.bmp.w;
    out->h = o->u.bmp.h;
    out->bpp = o->u.bmp.bpp;
    out->bits = o->u.bmp.bits;
    out->dc = o->u.bmp.dc;
    return 1;
}

int w16q_bitmap_prov(uint16_t h, const uint32_t **top, const uint32_t **below)
{
    const W16Obj *o = w16_obj_kind(h, GO_BITMAP);
    *top = NULL;
    *below = NULL;
    if (o == NULL) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    if (o->u.bmp.bpp == 8u && o->u.bmp.w > 0 && o->u.bmp.h > 0 &&
        o->u.bmp.prov.n == (uint32_t)o->u.bmp.w * (uint32_t)o->u.bmp.h) {
        *top = o->u.bmp.prov.top;
        *below = o->u.bmp.prov.below;
    }
    return 1;
}

int w16q_font(uint16_t h, W16qFont *out)
{
    const W16Obj *o = w16_obj_kind(h, GO_FONT);
    if (o == NULL) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    memset(out, 0, sizeof *out);
    if (!o->stock) {
        memcpy(out->lf, o->u.font.lf, sizeof out->lf);
    }
    out->face = w16_font_face_of(h);
    out->height = w16_font_height(out->face);
    out->ascent = w16_font_ascent(out->face);
    out->res_id = w16_font_res_id(out->face);
    return 1;
}

int w16q_font_prov_cell(uint32_t pface, uint8_t ch, int32_t *cw, int32_t *height, int32_t *ascent, uint16_t *res_id)
{
    return w16_font_prov_cell(pface, ch, cw, height, ascent, res_id);
}

int w16q_palette(uint16_t h, W16qPal *out)
{
    const W16Obj *o = w16_obj_kind(h, GO_PALETTE);
    if (o == NULL) {
        diag_note(&g_diag.bad_handles, h);
        return 0;
    }
    out->n = o->u.pal.n;
    out->entries = o->u.pal.e;
    out->realized = o->u.pal.realized;
    out->map = o->u.pal.map;
    return 1;
}

const uint8_t *w16q_screen(int32_t *w, int32_t *h)
{
    *w = W16_SCREEN_W;
    *h = W16_SCREEN_H;
    return w16_screen();
}

const uint8_t *w16q_system_rgb(void)
{
    return w16_system_rgb();
}

int w16q_cursor(W16qCursor *out)
{
    memset(out, 0, sizeof *out);
    out->handle = w16_current_cursor();
    if (out->handle == 0u) {
        return 0;
    }
    (void)w16_cursor_info(out->handle, &out->hinst, &out->id);
    return 1;
}

/* ---- extension M (ext-d1-draft-D.md 17 A-3) ----------------------------------------------------- */
int w16q_sys_track(W16Rect *band_outer, int *width)
{
    return w16_sys_track_info(band_outer, width);
}

static int fits16(int64_t v)
{
    return v >= -32768 && v <= 32767;
}

int w16q_draw_on(const W16Surf *dst, W16qOp *op)
{
    static W16Target t;                   /* its clip region is large: kept off the stack */
    W16Rect whole;
    W16Rect c;
    int set = 0;
    int fi;
    memset(&op->changed, 0, sizeof op->changed);
    op->result = 0;
    op->maxw = 0;
    if (op->op == W16Q_OP_COLOR) {
        W16Dc dc;
        memset(&dc, 0, sizeof dc);
        dc.palette = op->hpal;
        op->result = w16_color_phys(&dc, op->colorref);
        return 1;
    }
    if (dst == NULL || dst->px == NULL || dst->mono || dst->w < 1 || dst->h < 1 ||
        dst->stride < dst->w || dst->w > 32767 || dst->h > 32767 ||
        (int64_t)dst->stride * dst->h > (int64_t)INT32_MAX) {
        return -1;
    }
    /* every coordinate with its offset inside the 16-bit range the rasterisers take */
    if (!fits16((int64_t)op->ox) || !fits16((int64_t)op->oy) ||
        !fits16((int64_t)op->rect.l + op->ox) || !fits16((int64_t)op->rect.r + op->ox) ||
        !fits16((int64_t)op->rect.t + op->oy) || !fits16((int64_t)op->rect.b + op->oy) ||
        !fits16((int64_t)op->x0 + op->ox) || !fits16((int64_t)op->x1 + op->ox) ||
        !fits16((int64_t)op->y0 + op->oy) || !fits16((int64_t)op->y1 + op->oy)) {
        return -1;
    }
    memset(&t, 0, sizeof t);
    t.s = *dst;
    /* MODERN-02a (docs/modern-provenance-design.md 4): a caller surface has no planes and records
     * nothing, whatever its prov field holds (present's surfaces do not set it) */
    t.s.prov = NULL;
    t.s.pstride = 0;
    t.ox = op->ox;
    t.oy = op->oy;
    whole.l = 0;
    whole.t = 0;
    whole.r = (int16_t)dst->w;
    whole.b = (int16_t)dst->h;
    c = whole;
    if (!w16_rect_empty(&op->clip) && !w16_rect_intersect(&c, &op->clip, &whole)) {
        return 0;
    }
    rgn_clear(&t.clip);
    t.clip.n = 1;
    t.clip.r[0] = c;
    switch (op->op) {
    case W16Q_OP_FILLRECT:
    case W16Q_OP_FRAMERECT: {
        W16Paint p;
        memset(&p, 0, sizeof p);
        if (op->hbrush != 0u) {
            const W16Obj *br = w16_obj_kind(op->hbrush, GO_BRUSH);
            W16Dc dc;
            if (br == NULL) {
                diag_note(&g_diag.bad_handles, op->hbrush);
                return -1;
            }
            memset(&dc, 0, sizeof dc);
            dc.palette = op->hpal;
            dc.text_color = op->text_rgb;
            dc.bk_color = op->bk_rgb;
            w16_paint_brush(&p, &dc, br, 0);
        } else {
            p.style = W16_PAINT_SOLID;
            p.v = op->fg;
        }
        set = op->op == W16Q_OP_FILLRECT
                  ? w16_rast_fill(&t, &p, op->rect.l, op->rect.t, op->rect.r, op->rect.b, &op->changed)
                  : w16_rast_frame(&t, &p, &op->rect, &op->changed);
        break;
    }
    case W16Q_OP_LINE:
        set = w16_rast_line(&t, op->x0, op->y0, op->x1, op->y1, op->fg, op->pen_width, &op->changed);
        break;
    case W16Q_OP_TEXTOUT:
    case W16Q_OP_DRAWTEXT:
        /* 0: the system font; another handle must be a font (an unknown one is a bad handle) */
        if ((op->hfont != 0u && w16_obj_kind(op->hfont, GO_FONT) == NULL) || op->text == NULL ||
            op->len < 0) {
            diag_note(&g_diag.bad_handles, op->hfont);
            return -1;
        }
        fi = w16_font_face_of(op->hfont);
        if (op->prov_top != NULL) {
            /* MODERN-55: the caller's own plane receives the text's glyph words (gdi_font.c draw_run) */
            static W16ProvStore pst;
            pst.top = op->prov_top;
            pst.below = NULL;
            pst.n = (uint32_t)dst->stride * (uint32_t)dst->h;
            t.s.prov = &pst;
            t.s.pstride = dst->stride;
        }
        {
            int n = op->len > 512 ? 512 : op->len;   /* the API wrappers' text limit */
            if (op->op == W16Q_OP_TEXTOUT) {
                int32_t ax = 0;
                int32_t ay = 0;
                op->result = w16_text_draw(&t, fi, op->x0, op->y0, op->align, op->text, n,
                                           op->opaque != 0u, op->fg, op->bg, &ax, &ay, &op->changed,
                                           &set);
            } else {
                op->result = w16_text_box(&t, fi, op->text, n, &op->rect, op->format,
                                          op->opaque != 0u, op->fg, op->bg, &op->maxw, &op->changed,
                                          &set);
            }
        }
        break;
    default:
        return -1;
    }
    if (!set) {
        memset(&op->changed, 0, sizeof op->changed);
    }
    return set ? 1 : 0;
}

const W16qDiag *w16q_diag(void)
{
    return &g_diag;
}

#else
typedef int w16_obs_unused_t; /* CIV_OBSERVER 0: nothing (ext-d1-draft-A.md 9) */
#endif
