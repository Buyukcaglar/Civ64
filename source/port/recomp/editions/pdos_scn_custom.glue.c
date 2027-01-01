/*
 * pdos_scn_custom.glue.c - the DOS Customize World screens (extension D5e; pdos_scn_custom.h; SCENES 7.4, 10.3).  The
 * transition is a timeline of its own on the DOS session (the fade's M4 state is the session's); the questions and
 * the help screen follow the core's dialog 143 and dialog 135 at the sequencer's steps.  The core's state is read
 * with w16q_* under CIV_OBSERVER.
 *
 * This is civ64's own part: the view's life, the boxes' rows, the core's selections.  What the transition draws, the
 * questions' order, texts and places and the help screen are the program's own code, recompiled from the builder's
 * CIV.EXE (recomp/editions16.py; pdos_scn_custom.spec.py); it runs from one box to the next.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_assets.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_glyph.h"
#include "pdos_pal.h"
#include "pdos_registry.h"
#include "pdos_scene.h"
#include "pdos_scn_custom.h"
#include "pdos_seq.h"
#include "pdos_tl.h"
#include "pdos_ui.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_scnrc.h"

#ifdef CIV_NO_EDITION
SC_NO_PROGRAM(rc_custom)
SC_NO_PROGRAM(rc_custom_help)
#endif
/*@RECOMP*/

#define ROW_CUSTOM 6u                /* DOS-PROFILE row 6: CustomizeWorldDialog (the title branch) */
#define ROW_DLG 20u                  /* row 20: dialog 143 */
#define DLG_NOTE 135u                /* ShowTextNoteDialog's dialog (ShowHelpNote's help) */
#define VA_WORLD 0x12D838F4u         /* g_worldParams: 4 x i16, the radio index of each group (CustomizeWorldDialog's
                                        worldParams, the call site 11E0:081B) */
/* the places behind the four questions' calls of the box, in R:01A8:0623 on */
static const uint16_t g_site[PDOS_CUSTOM_QUESTIONS] = {0x0654u, 0x06B1u, 0x070Eu, 0x076Bu};
#define AT_FIRST 0x0623u             /* the first question */
#define D_VGA 0xD762u
#define D_TEXT 0xBA06u
#define D_HELP_KEY 0x2F9Cu           /* the help key ended the box */
#define LINES 6                      /* a question's lines: its header, three items (D5eR: no Cancel row) */
#define BOX_TEXT 160

enum { PC_START = 0, PC_PIC };

typedef struct Box {
    PdosMenuBox box;
    uint8_t text[BOX_TEXT];
    const uint8_t *line[LINES];
    int n;                           /* lines */
    int8_t rmap[LINES];              /* the box's item -> 4q + i */
    int nitems;
    uint8_t drawn;
} Box;

typedef struct Custom {
    uint8_t phase;                   /* PDOS_CU_* */
    int8_t q;                        /* the view's question */
    uint16_t dlg;                    /* dialog 143's window */
    uint16_t help;                   /* dialog 135's window (opened during the view), 0 none */
    uint16_t help_shown;             /* the dialog-135 window the help screen shows for, 0 none */
    int16_t sel[PDOS_CUSTOM_QUESTIONS];  /* the core's selections as last read, -1 unread */
    uint8_t unread;                  /* the core's state found unread in this view (noted once) */
    Box bx[PDOS_CUSTOM_QUESTIONS];
    uint8_t save[4 * PDOS_SCR_W * PDOS_SCR_H];   /* R:0866:25B6's copy of the screen (the PC-98's 640 x 400) */
    uint16_t topic;                  /* the help's topic, a string of DGROUP */
    uint16_t back;                   /* where the program goes on behind the help */
    uint8_t text[PDOS_CUSTOM_BUF];       /* DGROUP:BA06 as the help screen drew it */
} Custom;

static Custom g;
static PdosTl g_tl;
static PdosCustomQ g_q;
static PdosLogFn g_log;
static void *g_log_ctx;

static const char *const g_box_dos[PDOS_CUSTOM_QUESTIONS] = {"R:01A8:064F", "R:01A8:06AC", "R:01A8:0709",
                                                             "R:01A8:0766"};

void pdos_custom_set_query(PdosCustomQ q)
{
    g_q = q;
}

void pdos_custom_set_log(PdosLogFn fn, void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
    pdos_tl_set_log(&g_tl, fn, ctx);
}

/* a step line of the Customize program (sequence PDOS_SEQ_FX_FADE, the timeline's frame) */
static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_FX_FADE;
    s.frame = g_tl.state != PDOS_TL_IDLE ? pdos_frames_done(&g_tl.grid, t_us) : 0u;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

static void set_rows(int on)
{
    pdos_scene_set_ready(ROW_CUSTOM, on);
    pdos_scene_set_ready(ROW_DLG, on);
}

/* ---- the core's state ------------------------------------------------------------------------------------------ */
#if CIV_OBSERVER
static int def_query(uint16_t dlg, PdosCustomCore *o)
{
    int ok = 1;
    int i;
    (void)dlg;
    memset(o, 0, sizeof *o);
    for (i = 0; i < PDOS_CUSTOM_QUESTIONS; i++) {
        o->sel[i] = (int16_t)w16q_rd16((vptr_t)(VA_WORLD + 2u * (uint32_t)i), &ok);
    }
    return ok;
}
#endif

static int query(uint16_t dlg, PdosCustomCore *o)
{
    if (g_q != NULL) {
        memset(o, 0, sizeof *o);
        return g_q(dlg, o);
    }
#if CIV_OBSERVER
    return def_query(dlg, o);
#else
    (void)dlg;
    memset(o, 0, sizeof *o);
    return 0;
#endif
}

static void read_core(void)
{
    PdosCustomCore o;
    int i;
    if (!query(g.dlg, &o)) {
        if (!g.unread) {
            pdos_diag_note(PDOS_DIAG_SEQ);          /* the core's state unread: no highlight, the template's text
                                                       (noted once per view) */
            g.unread = 1u;
        }
        for (i = 0; i < PDOS_CUSTOM_QUESTIONS; i++) {
            g.sel[i] = -1;
        }
        return;
    }
    for (i = 0; i < PDOS_CUSTOM_QUESTIONS; i++) {
        g.sel[i] = (int16_t)(o.sel[i] >= 0 && o.sel[i] < PDOS_CUSTOM_ITEMS ? o.sel[i] : -1);
    }
}

uint16_t pdos_custom_ctl(uint16_t id)
{
#if CIV_OBSERVER
    uint16_t h;
    if (g.phase == PDOS_CU_NONE || g.dlg == 0u) {
        return 0u;
    }
    for (h = w16q_wnd_first(g.dlg); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) {
            return h;
        }
    }
    return 0u;
#else
    (void)id;
    return 0u;
#endif
}

/* ---- the program's calls --------------------------------------------------------------------------------------- */
static void box_called(int q, const uint8_t *text, int16_t x, int16_t y);

/* R:1FA1:0220(1, "custom.pic"): the picture with its palette into page 1 through pdos_load_pic (on EGA the E0
 * table and its rows; a picture the store does not give as 320 x 200 leaves page 1 as it is, PDOS_DIAG_FILE) */
static void load_custom(PdosMach *m, int page)
{
    const PdosPic *pic = pdos_pic(PDOS_F_CUSTOM_PIC);
    if (pic == NULL) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return;
    }
    (void)pdos_load_pic(m, page, pic, 1, 1);
}

static int custom_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    PdosTl *tl = (PdosTl *)r->user;
    if (kind == DOSC_INT) {                         /* the overlay manager: the help, O4:0000(topic) */
        g.back = (uint16_t)(c->ip + 3u);
        g.topic = (uint16_t)dosc_r16(c, c->ss, c->sp);
        return DOSC_WAIT;
    }
    if (kind != DOSC_FAR) {
        return SC_OTHER;
    }
    switch (v) {
    case 0x000004D4u: {                             /* fade(steps, red, green, blue) */
        PdosDac to;
        int i;
        memset(&to, 0, sizeof to);
        for (i = 0; i < 256; i++) {
            to.v[i][0] = (uint8_t)dosc_arg(c, kind, 1u);
            to.v[i][1] = (uint8_t)dosc_arg(c, kind, 2u);
            to.v[i][2] = (uint8_t)dosc_arg(c, kind, 3u);
        }
        tl->pc = PC_PIC;
        pdos_tl_fade(tl, &to, (int16_t)dosc_arg(c, kind, 0u), "R:01A8:05B6");
        pdos_tl_tail(tl);                           /* the core's dialog ending during the fade: the rest at once */
        return DOSC_WAIT;
    }
    case 0x1FA10220u:
        load_custom(r->m, (int)dosc_arg(c, kind, 0u));
        break;
    case 0x01A802A4u:                               /* the disk check: no output */
    case 0x000016AEu:                               /* the pointer moved: the host's (not modelled) */
        break;
    case 0x02380008u: {                             /* box(text, x, y) */
        int q;
        for (q = 0; q < PDOS_CUSTOM_QUESTIONS; q++) {
            if (c->ip == g_site[q]) {
                box_called(q, sc_mem(r, dosc_arg(c, kind, 0u)), (int16_t)dosc_arg(c, kind, 1u),
                           (int16_t)dosc_arg(c, kind, 2u));
            }
        }
        return DOSC_WAIT;
    }
    default:
        return SC_OTHER;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* ---- the transition (R:01A8:0591..0619) ------------------------------------------------------------------------ */
static int prog(PdosTl *tl)
{
    PdosMach *m = tl->m;
    ScRc r;
    int k;
    if (tl->pc == PC_START) {
        pdos_tl_step(tl, "custom", "R:01A8:0591", 0);
    }
    if (!sc_begin(&r, m, m->cur, 0, custom_calls, tl)) {
        return 0;
    }
    sc_set(&r, D_VGA, m->vga);
    /* EGA has no fade (OPT-GFX-EGA-03) */
    k = sc_go(&r, rc_custom, 0x01A8u, tl->pc == PC_START ? 0x0591u : 0x05BBu);
    sc_end(&r);
    if (k == DOSC_WAIT) {
        return 1;
    }
    pdos_compose_note_n_drawn();
    pdos_tl_step(tl, "custom_pic", "R:01A8:0611", 0);
    pdos_tl_step(tl, "pointer", "R:01A8:0619", 0);  /* R:01A8:0250: the pointer shown */
    return 0;
}

/* ---- the questions (R:01A8:0623..0792) ------------------------------------------------------------------------- */
static uint64_t g_ask_us;            /* the time of the boxes that a run draws */

/* the program from ip to its next box (drawn, g.q then its question), its help or its end: the DOSC_ result.  The
 * last box's answer is item 0 (the core keeps the answers), help: the help key ended it */
static int questions(uint16_t ip, int help, uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    ScRc r;
    int k;
    if (!sc_begin(&r, m, m->cur, 0, custom_calls, NULL)) {
        return DOSC_LOST;
    }
    g_ask_us = t_us;
    r.buf = D_TEXT;
    r.bufcap = BOX_TEXT;
    sc_set(&r, D_HELP_KEY, help);
    k = sc_go(&r, rc_custom, 0x01A8u, ip);
    sc_end(&r);
    return k;
}

static int is_item(const uint8_t *l)
{
    return l[0] == (uint8_t)' ' || l[0] == (uint8_t)'_';   /* R:1D05:04EF..04F5 */
}

/* the question's lines: the text split at its line feeds (each line ends with one; D5eR: no added row); 0 when there is
 * no text */
static int build(Box *b, int q, const uint8_t *t)
{
    uint32_t len = (uint32_t)strlen((const char *)t);
    uint32_t i;
    uint32_t start = 0u;
    size_t o = 0u;
    int k;
    b->n = 0;
    b->nitems = 0;
    if (len == 0u) {
        return 0;
    }
    for (i = 0u; i < len && b->n < LINES; i++) {
        if (t[i] == (uint8_t)'\n') {
            uint32_t n = i - start;
            if (o + n + 1u > sizeof b->text) {
                break;
            }
            memcpy(b->text + o, t + start, n);
            b->text[o + n] = 0u;
            b->line[b->n++] = b->text + o;
            o += n + 1u;
            start = i + 1u;
        }
    }
    for (k = 0; k < b->n; k++) {
        if (is_item(b->line[k]) && b->nitems < PDOS_CUSTOM_ITEMS) {
            b->rmap[b->nitems] = (int8_t)(4 * q + b->nitems);   /* a fourth item line would have no core radio */
            b->nitems++;
        }
    }
    return 1;
}

/* the box's rectangle restored from page 1 (the picture under a frameless box) */
static void restore_box(PdosMach *m, const Box *b)
{
    int16_t x = b->box.x;
    int16_t y = b->box.y;
    int16_t r = b->box.right < PDOS_SCR_W - 1 ? b->box.right : (int16_t)(PDOS_SCR_W - 1);
    int16_t bt = b->box.bottom < PDOS_SCR_H - 1 ? b->box.bottom : (int16_t)(PDOS_SCR_H - 1);
    if (r >= x && bt >= y) {
        pdos_copy_rect(pdos_mach_port(m, 1), x, y, (uint16_t)(r - x + 1), (uint16_t)(bt - y + 1), m->cur, x, y);
    }
}

static int sel_row(int q)
{
    return g.sel[q] >= 0 && g.sel[q] < PDOS_CUSTOM_ITEMS ? g.sel[q] : -1;
}

/* R:0238:0008(text, x, y): question q becomes the current one (D5eR: the box left stays as drawn, with its highlight);
 * its frameless box over the picture, the highlight on the core's selection; a box drawn before is first restored from
 * page 1 */
static void box_called(int q, const uint8_t *text, int16_t x, int16_t y)
{
    PdosMach *m = pdos_mn();
    Box *b = &g.bx[q];
    g.q = (int8_t)q;
    if (b->drawn) {
        restore_box(m, b);
    }
    if (!build(b, q, text)) {
        pdos_diag_note(PDOS_DIAG_FILE);
        b->drawn = 0u;
        return;
    }
    b->box.h8 = 0u;                                 /* DGROUP:3936 taken as FFFFh, as at the title */
    b->box.disabled = 0u;
    b->box.p98 = (uint8_t)(m->p98 ? PDOS_P98W_TITLE : 0u);   /* OPT-GFX-PC98-05: the title's words (root 1000:02D7) */
    (void)pdos_menubox_layout(&b->box, m, m->cur, b->line, b->n, x, y);
    pdos_menubox_draw(m, m->cur, &b->box, b->line);
    pdos_menubox_select(m->cur, &b->box, sel_row(q));
    b->drawn = 1u;
    pdos_compose_note_n_drawn();
    log_step("custom_box", g_box_dos[q], q, g_ask_us);
}

/* each drawn box's highlight follows the core's selection of its group (C.12.7) */
static void follow(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    int q;
    for (q = 0; q < PDOS_CUSTOM_QUESTIONS; q++) {
        Box *b = &g.bx[q];
        int want = sel_row(q);
        if (b->drawn && b->box.sel != want) {
            pdos_menubox_select(m->cur, &b->box, want);
            pdos_compose_note_n_drawn();
            log_step("custom_sel", "R:1D05:0238", 4 * q + (want < 0 ? 3 : want), t_us);
        }
    }
}

/* ---- the help screen (O4:0000) ---------------------------------------------------------------------------------- */
static void save_screen(PdosMach *m)
{
    PdosSurf *s = &m->page[0];
    int32_t r;
    size_t w = (size_t)(s->w < 2 * PDOS_SCR_W ? s->w : 2 * PDOS_SCR_W);
    for (r = 0; r < 2 * PDOS_SCR_H && r < s->h; r++) {
        memcpy(g.save + (size_t)r * w, s->px + (size_t)r * (size_t)s->stride, w);
    }
}

static void restore_screen(PdosMach *m)
{
    PdosSurf *s = &m->page[0];
    int32_t r;
    size_t w = (size_t)(s->w < 2 * PDOS_SCR_W ? s->w : 2 * PDOS_SCR_W);
    for (r = 0; r < 2 * PDOS_SCR_H && r < s->h; r++) {
        memcpy(s->px + (size_t)r * (size_t)s->stride, g.save + (size_t)r * w, w);
    }
    pdos_surf_dirty(s, 0, 0, s->w, s->h);
}

typedef struct HelpRun {
    int drawn;
} HelpRun;

static int help_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    HelpRun *h = (HelpRun *)r->user;
    if (kind != DOSC_FAR) {
        return SC_OTHER;
    }
    switch (v) {
    case 0x1F4D01ADu: {                             /* the section of HELP.TXT into the text buffer: 1 when it is there */
        const uint8_t *t = NULL;
        uint32_t len = 0u;
        c->ax = 0u;
        if (pdos_text_section(PDOS_F_HELP_TXT, (const char *)sc_mem(r, dosc_arg(c, kind, 1u)), &t, &len) >= 0 &&
            t != NULL) {
            sc_cat(r, r->buf, t, len);
            c->ax = 1u;
        }
        break;
    }
    case 0x086625B6u:
        save_screen(r->m);
        break;
    case 0x14590918u:                               /* drawn: the wait is the core's */
        h->drawn = 1;
        return DOSC_WAIT;
    default:
        return SC_OTHER;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* O4:0000(topic) for the view's question: 1 when the help screen is drawn */
static int help_show(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    HelpRun h;
    ScRc r;
    int q = g.q >= 0 && g.q < PDOS_CUSTOM_QUESTIONS ? g.q : PDOS_CUSTOM_QUESTIONS - 1;
    g.text[0] = 0u;
    h.drawn = 0;
    g.topic = 0u;
    if (questions(g_site[q], 1, t_us) == DOSC_WAIT && g.topic != 0u && sc_begin(&r, m, m->cur, 0, help_calls, &h)) {
        int topic = g.topic;
        r.buf = D_TEXT;
        r.bufcap = (uint16_t)sizeof g.text;
        (void)sc_call(&r, rc_custom_help, SC_DOVL, 0x0000u, 1, &topic);
        memcpy(g.text, sc_mem(&r, D_TEXT), sizeof g.text);
        sc_end(&r);
    }
    if (!h.drawn) {
        log_step("help_none", "O4:0045", q, t_us);  /* R:1F4D:01AD found nothing: no help screen (O4:0045) */
        return 0;
    }
    pdos_compose_note_n_drawn();
    log_step("help", "O4:0000", q, t_us);
    return 1;
}

/* O4:009B: the screen restored, then the program goes on: the question again, and after the fourth question's help the
 * third */
static void help_end(uint64_t t_us)
{
    PdosMach *m = pdos_mn();
    restore_screen(m);                              /* R:0866:25D7 */
    pdos_compose_note_n_drawn();
    log_step("help_end", "O4:009B", g.q, t_us);
    g.phase = PDOS_CU_ASK;
    if (g.q >= 0 && g.q < PDOS_CUSTOM_QUESTIONS) {
        (void)questions(g.back, 0, t_us);
    }
}

/* ---- the view ------------------------------------------------------------------------------------------------ */
void pdos_custom_reset(PdosTlSession *ses)
{
    memset(&g, 0, sizeof g);
    g.q = -1;
    pdos_tl_bind(&g_tl, prog, pdos_mn(), ses, NULL);
    pdos_tl_set_log(&g_tl, g_log, g_log_ctx);
    set_rows(0);
}

static void to_none(void)
{
    g.phase = PDOS_CU_NONE;
    g.q = -1;
    g.dlg = 0u;
    g.help = 0u;
    g.help_shown = 0u;
    set_rows(0);
}

void pdos_custom_abandon(uint64_t t_us)
{
    if (g.phase == PDOS_CU_NONE) {
        return;
    }
    pdos_tl_abandon(&g_tl, t_us);
    to_none();
}

void pdos_custom_enter(uint64_t t_us)
{
    (void)t_us;
    if (g.phase != PDOS_CU_NONE) {
        return;
    }
    g.phase = PDOS_CU_WAIT;                         /* the title's screen until the transition (no A frame between) */
    g.q = -1;
    g.dlg = 0u;
    set_rows(1);
}

void pdos_custom_open(const PdosCore *c, uint64_t t_us)
{
    int i;
    if (c->dlg_custom == 0u) {
        return;                                     /* the window unknown (counted by the sequencer) */
    }
    if (g.phase != PDOS_CU_NONE && g.phase != PDOS_CU_WAIT) {
        pdos_diag_note(PDOS_DIAG_SEQ);              /* C.11.6: a second dialog 143 while the view runs */
        pdos_tl_abandon(&g_tl, t_us);
    }
    for (i = 0; i < PDOS_CUSTOM_QUESTIONS; i++) {
        g.bx[i].drawn = 0u;
        g.sel[i] = -1;
    }
    g.unread = 0u;
    g.q = 0;
    g.dlg = c->dlg_custom;
    g.help = 0u;
    g.help_shown = 0u;
    g.phase = PDOS_CU_FADE;
    read_core();                                    /* a probe step */
    set_rows(1);
    pdos_tl_start(&g_tl, PDOS_SEQ_FX_FADE, t_us);   /* the fade's first steps at t (M2) */
}

void pdos_custom_run(uint64_t t_us)
{
    if (g.phase != PDOS_CU_FADE) {
        return;
    }
    pdos_tl_run(&g_tl, t_us);
    if (!pdos_tl_running(&g_tl)) {
        g.phase = PDOS_CU_ASK;                      /* R:01A8:061D: [2F9A] := 1, the first question */
        g.q = -1;
        (void)questions(AT_FIRST, 0, t_us);
    }
}

void pdos_custom_on_event(const ObsEvent *e)
{
    if (g.phase == PDOS_CU_NONE || e->hwnd == 0u) {
        return;
    }
    if (e->type == OBS_DLG_CREATE && e->u.create.tmpl == DLG_NOTE && g.phase != PDOS_CU_DONE &&
        g.phase != PDOS_CU_WAIT) {
        g.help = e->hwnd;                           /* ShowHelpNote's dialog 135 (the core's help request) */
    } else if ((e->type == OBS_WND_DESTROY || e->type == OBS_WND_CREATE) && e->hwnd == g.help) {
        g.help = 0u;
    }
}

void pdos_custom_sync(const PdosCore *c, uint64_t t_us, int core_point)
{
    if (g.phase == PDOS_CU_NONE) {
        return;
    }
    if (c->scene != PDOS_CS_CUSTOM) {
        if (pdos_tl_running(&g_tl)) {
            pdos_tl_finish(&g_tl, t_us);            /* the transition's tail at once */
        }
        to_none();                                  /* the core left Customize (Birth, or the title again) */
        return;
    }
    if (g.phase == PDOS_CU_WAIT) {
        return;                                     /* dialog 143 not yet open */
    }
    if (g.phase != PDOS_CU_DONE && c->dlg_custom != g.dlg) {
        if (pdos_tl_running(&g_tl)) {
            pdos_tl_finish(&g_tl, t_us);
        }
        if (g.phase == PDOS_CU_HELP) {
            restore_screen(pdos_mn());
            pdos_compose_note_n_drawn();
        }
        g.phase = PDOS_CU_DONE;                     /* the dialog closed: the screen stays to the core's next scene */
        g.help = 0u;
        g.help_shown = 0u;
        log_step("custom_end", "R:01A8:078E", g.q, t_us);
        return;
    }
    if (g.phase == PDOS_CU_DONE) {
        return;
    }
    if (core_point) {
        read_core();
    }
    if (g.phase == PDOS_CU_FADE && g.help != 0u) {
        pdos_tl_finish(&g_tl, t_us);                /* a help request during the transition (not a DOS input) */
        g.phase = PDOS_CU_ASK;
        g.q = -1;
        (void)questions(AT_FIRST, 0, t_us);
    }
    if (g.phase == PDOS_CU_ASK && g.help != 0u && g.help != g.help_shown) {
        g.help_shown = g.help;
        if (help_show(t_us)) {
            g.phase = PDOS_CU_HELP;
            return;
        }
    }
    if (g.phase == PDOS_CU_HELP && g.help == 0u) {
        g.help_shown = 0u;
        help_end(t_us);
    }
    if (g.phase == PDOS_CU_ASK) {
        if (g.help == 0u) {
            g.help_shown = 0u;
        }
        follow(t_us);
    }
}

int pdos_custom_next(uint64_t t_us)
{
    if (g.phase != PDOS_CU_ASK || g.q < 0 || g.q >= PDOS_CUSTOM_QUESTIONS) {
        return 0;
    }
    log_step("custom_next", "R:0238:0008", g.q, t_us);
    if (questions(g_site[g.q], 0, t_us) != DOSC_WAIT) {
        g.q = PDOS_CUSTOM_QUESTIONS;                /* every question answered, the boxes stay */
    }
    return 1;
}

int pdos_custom_phase(void)
{
    return (int)g.phase;
}

int pdos_custom_q(void)
{
    return g.phase != PDOS_CU_NONE ? (int)g.q : -1;
}

int pdos_custom_pointer_hidden(void)
{
    return pdos_tl_running(&g_tl) || g.phase == PDOS_CU_HELP;
}

uint16_t pdos_custom_help_wnd(void)
{
    return (g.phase == PDOS_CU_HELP || g.phase == PDOS_CU_ASK) ? g.help : 0u;
}

const PdosMenuBox *pdos_custom_box(void)
{
    if (g.phase != PDOS_CU_ASK || g.q < 0 || g.q >= PDOS_CUSTOM_QUESTIONS || !g.bx[g.q].drawn) {
        return NULL;
    }
    return &g.bx[g.q].box;
}

const int8_t *pdos_custom_rows(int *n)
{
    if (pdos_custom_box() == NULL) {
        if (n != NULL) {
            *n = 0;
        }
        return NULL;
    }
    if (n != NULL) {
        *n = g.bx[g.q].nitems;
    }
    return g.bx[g.q].rmap;
}

const PdosTl *pdos_custom_tl(void)
{
    return &g_tl;
}

int pdos_custom_drawn(int q)
{
    return q >= 0 && q < PDOS_CUSTOM_QUESTIONS && g.bx[q].drawn;
}

int pdos_custom_box_sel(int q)
{
    return pdos_custom_drawn(q) ? (int)g.bx[q].box.sel : -1;
}

int pdos_custom_stale(void)
{
    PdosCustomCore o;
    int q;
    int n = 0;
    if (g.phase != PDOS_CU_ASK || g.dlg == 0u || !query(g.dlg, &o)) {
        return 0;
    }
    for (q = 0; q < PDOS_CUSTOM_QUESTIONS; q++) {
        int want = o.sel[q] >= 0 && o.sel[q] < PDOS_CUSTOM_ITEMS ? o.sel[q] : -1;
        if (g.bx[q].drawn && g.bx[q].box.sel != want) {
            n++;
        }
    }
    return n;
}

const uint8_t *pdos_custom_help_text(void)
{
    return g.text;
}
