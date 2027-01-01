/*
 * pdos_scn_setup.glue.c - the DOS setup pages (extension D5c; pdos_scn_setup.h; SCENES 9, 9.1..9.3; draft B 11.5;
 * draft C C.8.7, C.8.8, C.12.7) and the name pages (extension D5d; SCENES 9.4, 9.5, 10.4; B 11.2; C.9).  Portable
 * C; the w16 reads (the core's control texts, its EDIT control) are under CIV_OBSERVER.
 *
 * This is civ64's own part: the view that follows the core, the boxes' rows, the name field's text and capacity, the
 * dialogs' shadows.  What the pages show and where (texts, lists, portraits, restores, the name pages, the field, its
 * cells and its cursor) is the programs' own code, recompiled from the builder's CIV.EXE and, on the PC-98 driver, the
 * PC-98's (recomp/editions16.py; pdos_scn_setup.spec.py).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_pal.h"
#include "pdos_registry.h"
#include "pdos_scn_custom.h"
#include "pdos_scn_fame.h"
#include "pdos_scn_init.h"
#include "pdos_scn_setup.h"
#include "pdos_seq.h"
#include "pdos_shadow.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_scnrc.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)
SC_NO_PROGRAM(rc_setup)
SC_NO_PROGRAM(rc_name)
SC_NO_PROGRAM(rc_field)
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
SC_NO_PROGRAM(rc_setup98)
SC_NO_PROGRAM(rc_field98)
#endif
/*@RECOMP*/
#define D_TEXT 0xBA06u               /* the text buffer, DOS's and the PC-98's */
#define N_TEXT 0xA3EAu
#define D_MOUSE 0x1A3Cu
#define D_COMP 0xD2F4u               /* the competition; the PC-98's [BCE2] */
#define N_COMP 0xBCE2u
#define D_TRIBE 0xD7EEu
#define D_PLURALS 0x1992u            /* the civilizations' plurals, near pointers */
#define D_CARET 0x68CCu              /* the field: the caret's cell, its width and its place */
#define D_CUR_W 0x68CEu
#define D_CUR_X 0x68D0u
#define N_CARET 0x798Au
#define N_CUR_W 0x798Cu
#define N_CUR_X 0x798Eu

#define DLG_SETUP 144u               /* RunNewGameSetup's dialog (DOS-PROFILE row 21) */
#define DLG_INIT 151u                /* extension D5d: its introduction-text dialog (row 27), owned likewise */
#define DLG_CUSTOM 143u              /* extension D5e: Customize World (row 20), owned likewise */
#define DLG_NOTE 135u                /* extension D5e: ShowHelpNote's dialog, owned while the Customize view runs */
#define DLG_PICTURE 148u             /* extension D5f: the intro movie's dialog and ShowHallOfFame's, owned likewise */
#define ID_GOBACK 102u               /* its Go Back (claude/docs/resources.md DIALOG 144) */
#define ID_ITEM0 500u                /* MenuZ's first radio: the tribe list's "Custom." */
#define MAXDLG 8                     /* dialog-144 windows known at once */
#define TEXTBUF 640                  /* a page's lines with their NULs */
#define NAME_MAX 0x16                /* a record's name: +20h up to the tune word at +36h */
#define FIELD_MAX 0x10               /* its plural: +10h up to the name at +20h */
#define CELLS_MAX (PDOS_NAME_TEXT * 3)   /* D5d: a field's folded cells (pdos_fold_byte: at most 3 bytes a byte) */

const char pdos_setup_custom_text[] = "Custom.";

typedef struct View {                /* what page 0 shows (B 11.5: step, row, the added rows' texts) */
    uint8_t phase;                   /* PDOS_SP_* */
    uint8_t step;                    /* 0..2 */
    int8_t d, r0;                    /* the difficulty and its DOS row drawn (-1: none) */
    int8_t comp, r1;                 /* the competition 2..6 and the competition page's chosen row */
    int8_t r2;                       /* the tribe page's chosen DOS row */
    uint8_t gb_dis;                  /* the Go Back row disabled (colour 3) */
    uint8_t gb[PDOS_SETUP_TEXT];     /* its text (DOS bytes) */
    uint8_t cu[PDOS_SETUP_TEXT];     /* the Custom row's text (the tribe page) */
    uint8_t custom;                  /* D5d, a name page: the tribe was "Custom." (step 3's background, step 4's
                                        plural is the typed tribe name) */
    uint8_t tn[PDOS_SETUP_TEXT];     /* D5d, step 4 after "Custom.": the typed tribe name (folded) */
} View;

typedef struct Field {               /* extension D5d: the name page's field (O23:0414, O23:06C1) */
    uint8_t valid;                   /* the core's EDIT read */
    uint16_t edit;                   /* the EDIT window read */
    uint32_t events;                 /* PdosCore.edit_events at the read */
    uint32_t bevents;                /* PdosCore.edit_events at the blink's restart */
    char text[PDOS_NAME_TEXT];
    uint16_t caret, limit;
    uint8_t cell[CELLS_MAX];         /* the folded text, a byte a cell */
    int16_t cells;                   /* its cells */
    int16_t caret_cell;
    int16_t n, first;                /* the cells drawn (the capacity) and the first one shown */
    int16_t drawn_n;                 /* the capacity of the drawn frame, 0 none */
    int16_t at_x, at_y, at_max;      /* the program's place and length of the field (PC-98 pixels on that driver) */
    int16_t cur_x, cur_w;            /* [68D0], [68CE] (O23:073B..0756) */
    uint8_t cur_on;                  /* the cursor cell recoloured 15 -> 11 */
    PdosBlink blink;
} Field;

typedef struct Page {                /* one page's box */
    PdosMenuBox box;
    int nlines;
    const uint8_t *line[PDOS_SETUP_LINES];
    uint8_t text[TEXTBUF];
    int8_t rmap[PDOS_SETUP_LINES];   /* the box's row -> the core's item */
    int nrows;                       /* D5cR: the box's item rows (the DOS rows only) */
    int ncore;                       /* the core MenuZ's items (the tribe page's: its rows and Custom., item 0) */
    int gb_row;                      /* D5cR: -1 (no added Go Back row) */
} Page;

typedef struct Setup {
    PdosMach *m;
    uint8_t active;                  /* from the hand-over until play or C.11.6 */
    uint8_t drawn;                   /* page 0 holds v */
    uint8_t boxed;                   /* v is a page and pg its drawn box */
    uint8_t text_active;             /* the core's name page runs (RunTextInputDialog; D5d: the name page) */
    uint8_t custom;                  /* D5d: the tribe page's last choice was "Custom." */
    uint8_t tn[PDOS_SETUP_TEXT];     /* D5d: the tribe name the core's EDIT held at step 3 (folded) */
    uint8_t diffs;                   /* D5d: page 1 holds DIFFS.PIC (load_diffs since the reset) */
    Field f;
    uint8_t core_ready;              /* the core's setup MenuZ is ready at the page's step */
    View v;
    Page pg;                         /* the shown page's box (phase PAGE) */
    int8_t cbar;                     /* D5cR: the tribe page's bar when the core's Custom. ended it (the name pages'
                                        background; DOS's bar always on a row, so row 0 when unknown) */
    uint8_t want_phase, want_step;   /* the view the core's flow asks for */
    int8_t view_row;                 /* the box's own row (T4, C.8.7) */
    uint32_t exits;                  /* PdosCore.setup_mz_exits seen */
    int8_t d, r0, comp, r1, r2;      /* the choices so far (-1: none) */
    uint16_t q_dlg;                  /* the MenuZ dialog whose controls were read last */
    uint32_t q_exits;
    uint8_t q_valid;
    PdosSetupCtl ctl;
    uint32_t text_diffs;
    uint16_t dlg[MAXDLG];
    int ndlg;
} Setup;

static Setup g;
static PdosSetupQ g_q;
static PdosSetupEditQ g_eq;
static PdosSetupLogFn g_log;
static uint8_t g_mark;               /* the owned shadows' context */
static uint8_t g_mark_view;          /* extension D5f: the DOS view's picture windows' (the movie, the Hall of Fame) */
static uint16_t g_movie;             /* extension D5f: the intro movie's dialog 148 (pdos_seq_movie_opening) */

static void slog(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    if (g_log != NULL) {
        g_log(op, dos, arg, t_us);
    }
}

void pdos_setup_set_log(PdosSetupLogFn fn)
{
    g_log = fn;
    pdos_init_set_log(fn);                                     /* D5d: dialog 151's step line */
}

void pdos_setup_set_edit_query(PdosSetupEditQ q)
{
    g_eq = q;
}

void pdos_setup_set_query(PdosSetupQ q)
{
    g_q = q;
}

uint32_t pdos_setup_text_diffs(void)
{
    return g.text_diffs;
}

/* ---- the dialog-144 windows and the shadow owner "setup" (draft B 7.5) ------------------------------------------ */
int pdos_setup_is_dialog(uint16_t hwnd)
{
    int i;
    for (i = 0; i < g.ndlg && hwnd != 0u; i++) {
        if (g.dlg[i] == hwnd) {
            return 1;
        }
    }
    return 0;
}

static void dlg_forget(uint16_t hwnd)
{
    int i;
    for (i = 0; i < g.ndlg; i++) {
        if (g.dlg[i] == hwnd) {
            g.dlg[i] = g.dlg[--g.ndlg];
            return;
        }
    }
}

void pdos_setup_on_event(const ObsEvent *e)
{
    switch (e->type) {
    case OBS_DLG_CREATE:
        dlg_forget(e->hwnd);
        if (e->hwnd != 0u && e->u.create.tmpl == DLG_PICTURE && pdos_seq_movie_opening()) {
            g_movie = e->hwnd;                      /* extension D5f: the intro movie's window (ra 11E0:0044) */
        }
        if (e->hwnd != 0u && (e->u.create.tmpl == DLG_SETUP || e->u.create.tmpl == DLG_INIT ||
                              e->u.create.tmpl == DLG_CUSTOM ||
                              (e->u.create.tmpl == DLG_NOTE && pdos_custom_phase() != PDOS_CU_NONE))) {
            if (g.ndlg < MAXDLG) {
                g.dlg[g.ndlg++] = e->hwnd;
            } else {
                pdos_diag_note(PDOS_DIAG_SEQ);      /* more dialogs 144 than the listing opens: drawn unowned */
            }
        }
        break;
    case OBS_WND_CREATE:                            /* a recycled handle */
    case OBS_WND_DESTROY:
        dlg_forget(e->hwnd);
        if (e->hwnd != 0u && e->hwnd == g_movie) {
            g_movie = 0u;                           /* extension D5f */
        }
        break;
    default:
        break;
    }
}

/* a window of template 144 (or 151, D5d; 143 and the Customize view's 135, D5e; extension D5f: the intro movie's
 * dialog 148 and ShowHallOfFame's while its screen shows, the DOS view's picture windows), for the DOS rule set: its
 * shadow is the owner's, never attached to page 0 */
static int view_window(uint16_t key)
{
    return key != 0u && (key == g_movie || key == pdos_fame_wnd());
}

static int own_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res,
                     void **sctx, void *ctx)
{
    int32_t w = pdos_shadow_logical_size(dev_w);
    int32_t h = pdos_shadow_logical_size(dev_h);
    (void)ctx;
    if (kind != PDOS_SK_WINDOW || rule_set != PDOS_RS_DOS || (!pdos_setup_is_dialog(key) && !view_window(key))) {
        return 0;
    }
    res->res = PDOS_RES_LOGICAL;
    res->w = w < 1 ? 1 : w;
    res->h = h < 1 ? 1 : h;
    *sctx = view_window(key) ? (void *)&g_mark_view : (void *)&g_mark;
    return 1;
}

/* extension D5f: the core's drawing into the DOS view's picture windows (the intro movie's frames, the title's
 * backdrop, Birth's frames and captions, the clears of the title branches, the Hall of Fame's text) is replaced by the
 * DOS screens until the core's play; in play (a movie window still open) it is the engine's again, except the Hall of
 * Fame's while its screen shows */
static int view_drawn(void)
{
    const PdosCore *c = pdos_seq_core();
    return pdos_fame_shown() || c == NULL || c->scene != PDOS_CS_PLAY;
}

/* the core's own drawing into dialog 144 (its backdrop, header and option texts, the clears between its steps):
 * the DOS screens are drawn from DOS content instead (handled: nothing drawn, nothing unexplained) */
static int own_draw(PdosShadow *s, const struct ObsDraw *d, void *ctx)
{
    (void)d;
    (void)ctx;
    return pdos_shadow_ctx(s) != (void *)&g_mark_view || view_drawn();
}

/* a copy into dialog 144 likewise; a copy out of it (none in the listing) is the engine's */
static int own_copy(PdosShadow *dst, PdosShadow *src, const struct ObsDraw *d, void *ctx)
{
    (void)src;
    (void)d;
    (void)ctx;
    return dst != NULL && (pdos_shadow_ctx(dst) == (void *)&g_mark ||
                           (pdos_shadow_ctx(dst) == (void *)&g_mark_view && view_drawn()));
}

static const PdosShadowHooks g_hooks = {(uint8_t)PDOS_RSBIT(PDOS_RS_DOS), own_claim, own_draw, own_copy, NULL, NULL};

/* ---- the text (SCENES 9.1..9.3) ----------------------------------------------------------------------------------- */
/* the core's text of an added row (a control's window text): '&' marks removed ("&&" kept as '&'), folded to DOS
 * bytes (pdos_fold, 10.4), at most PDOS_SETUP_TEXT - 1 bytes; the constant when the text is empty */
static void core_text(uint8_t *out, const char *text, const char *dflt)
{
    uint8_t raw[PDOS_SETUP_TEXT];
    size_t n = 0u;
    size_t i;
    const char *s = (text != NULL && text[0] != '\0') ? text : dflt;
    for (i = 0u; s[i] != '\0' && n < sizeof raw - 1u; i++) {
        if (s[i] == '&' && s[i + 1] != '&') {
            continue;
        }
        if (s[i] == '&') {
            i++;
        }
        raw[n++] = (uint8_t)s[i];
    }
    raw[n] = 0u;
    (void)pdos_fold(raw, n, out, PDOS_SETUP_TEXT);
}

static int is_item(const uint8_t *l)
{
    return l[0] == (uint8_t)' ' || l[0] == (uint8_t)'_';   /* R:1D05:04EF..04F5 */
}

static void add_line(Page *pg, size_t *o, const uint8_t *s, size_t n)
{
    if (pg->nlines >= PDOS_SETUP_LINES || *o + n + 2u > TEXTBUF) {
        return;
    }
    pg->line[pg->nlines++] = pg->text + *o;
    memcpy(pg->text + *o, s, n);
    pg->text[*o + n] = 0u;
    *o += n + 1u;
}

/* the page of `step` from the program's text: cut into lines (a last segment without a line feed dropped,
 * R:1D05:05D5..05DB), DOS's rows only (D5cR); the row map; 0 when there is no text */
static int page_of(Page *pg, int step, const uint8_t *raw)
{
    size_t o = strlen((const char *)raw);
    size_t to = 0u;
    size_t i;
    size_t start = 0u;
    int k;
    int items = 0;
    memset(pg, 0, sizeof *pg);
    pg->gb_row = -1;
    for (i = 0u; i < o; i++) {
        if (raw[i] == (uint8_t)'\n') {
            add_line(pg, &to, raw + start, i - start);
            start = i + 1u;
        }
    }
    /* D5cR (the user's direction of 2026-10-16): no added row - neither P17's Go Back nor ruling 4's "Custom." -
       so the box is DOS's own; the core's Custom. (item 0) is reached as DOS reaches it, by Escape or a release
       outside the tribe box (the DOS -1, SCENES 9.3) */
    for (k = 0; k < pg->nlines; k++) {
        if (!is_item(pg->line[k])) {
            continue;
        }
        if (items < PDOS_SETUP_LINES) {
            pg->rmap[items] = (int8_t)(step == 2 ? items + 1 : items);   /* C.12.5: tribe row k is item k + 1 */
        }
        items++;
    }
    if (items < 1) {
        return 0;
    }
    pg->nrows = items < PDOS_SETUP_LINES ? items : PDOS_SETUP_LINES;
    pg->ncore = step == 2 ? items + 1 : items;                 /* the tribe page's core list: Custom. and the rows */
    return 1;
}

/* the row of the core's item in a built page (its rows; the box need not be laid out); -1: the item has no row (the
 * tribe page's Custom., D5cR) */
static int row_of_item(const Page *pg, int item)
{
    int r;
    for (r = 0; r < pg->nrows && r < PDOS_SETUP_LINES; r++) {
        if (pg->rmap[r] == item) {
            return r;
        }
    }
    return -1;
}

/* ---- the screens ---------------------------------------------------------------------------------------------- */
static PdosMach *mach(void)
{
    return g.m != NULL ? g.m : pdos_mn();
}

static PdosPort *page1(PdosMach *m)
{
    return pdos_mach_port(m, 1);
}

/* R:01A8:08A8: R:1FA1:0220(1, "diffs.pic"): the picture with its palette into page 1 through pdos_load_pic (on EGA
 * the E0 table and its rows; a picture the store does not give as 320 x 200 leaves page 1 as it is, PDOS_DIAG_FILE) */
static void load_diffs(PdosMach *m)
{
    const PdosPic *pic = pdos_pic(PDOS_F_DIFFS_PIC);
    if (pic == NULL) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return;
    }
    if (pdos_load_pic(m, 1, pic, 1, 1)) {
        g.diffs = 1u;
    }
}

void pdos_setup_diffs(PdosMach *m)
{
    if (!g.diffs) {
        load_diffs(m != NULL ? m : mach());
    }
}

/* R:0238:0008(text, x, y): the box laid out over the current screen and drawn, the highlight on `row`
 * (R:1D05:0031; DGROUP:3936 taken as FFFFh, as at the title: no 8-pixel rows) */
static int draw_box(PdosMach *m, Page *pg, int step, const uint8_t *text, int16_t x, int16_t y, int row)
{
    if (!page_of(pg, step, text)) {
        return 0;
    }
    pg->box.h8 = 0u;
    pg->box.disabled = 0u;                                     /* D5cR: no disabled Go Back row */
    pg->box.p98 = (uint8_t)(m->p98 ? PDOS_P98W_SETUP : 0u);   /* OPT-GFX-PC98-05: OVL07 1000:002D's words */
    (void)pdos_menubox_layout(&pg->box, m, m->cur, pg->line, pg->nlines, x, y);
    pdos_menubox_draw(m, m->cur, &pg->box, pg->line);
    if (row < 0 || row >= pg->box.nitems) {
        row = -1;
    }
    pdos_menubox_select(m->cur, &pg->box, row);
    return 1;
}

/* a result screen's box as the choice left it: draw_box, then on EGA the chosen row's recolour 11 -> 15 before the
 * wait(20) (R:1D05:034E..0435, pdos_menubox_confirm; OPT-GFX-EGA-03); on VGA draw_box alone */
static void draw_chosen(PdosMach *m, Page *pg, int step, const uint8_t *text, int16_t x, int16_t y, int row)
{
    if (draw_box(m, pg, step, text, x, y, row)) {
        pdos_menubox_confirm(m, m->cur, &pg->box, pg->box.sel, 0);
    }
}

/* ---- the program's pages (O5:0007..0645) ------------------------------------------------------------------------- */
enum { RUN_VIEW = 0, RUN_TEXT, RUN_COMP };
typedef struct SetupRun {
    const View *v;
    int mode;                        /* RUN_TEXT: up to the box, its text into `text`; RUN_COMP: the clamp's result */
    int row;                         /* the highlight of the view's own page */
    int boxed;
    int comp;
    uint8_t *text;                   /* TEXTBUF */
    Page tmp;
} SetupRun;

/* OPT-GFX-PC98-03: the PC-98's OVL07 03D9..0400, behind the tribe page's restore */
static void more_restore98(ScRc *r, DosCpu *c, int comp)
{
    static const uint16_t at[3] = {0x1BE6u, 0x1ACCu, N_COMP};
    int was[3];
    int i;
    DosCpu n = *c;
    for (i = 0; i < 3; i++) {
        was[i] = sc_get(r, at[i]);
    }
    sc_edition(r, 1);
    sc_set(r, N_COMP, comp);
    n.sp = (uint16_t)(c->sp - 0x40u);
    n.cs = SC_NOVL;
    n.ip = 0x03D9u;
    (void)rc_setup98(&n);
    sc_edition(r, 0);
    for (i = 0; i < 3; i++) {
        sc_set(r, at[i], was[i]);
    }
}

static int setup_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    SetupRun *q = (SetupRun *)r->user;
    const View *w = q->v;
    if (kind != DOSC_FAR || r->p98) {
        return SC_OTHER;
    }
    switch (v) {
    case 0x20451E62u:                               /* strcpy: a page's text begins */
        if (q->mode == RUN_VIEW && c->ip == 0x0047u && w->d < 0 && !(w->step == 0 && w->phase == PDOS_SP_PAGE)) {
            dosc_ret(c, kind, 0u);                  /* no difficulty known: its page is left out */
            c->ip = 0x012Eu;
            return 0;
        }
        if (q->mode == RUN_VIEW && c->ip == 0x013Bu && w->step == 0) {
            return DOSC_WAIT;                       /* the difficulty's result screen */
        }
        return SC_OTHER;
    case 0x20451E22u:                               /* strcat: no plural of a tribe that is not in the table */
        if (c->ip != 0x0558u || *sc_mem(r, D_TEXT) != 0u) {
            return SC_OTHER;
        }
        break;
    case 0x1DC4007Cu:                               /* clamp: the competition from the row */
        q->comp = pdos_clamp16((int16_t)dosc_arg(c, kind, 0u), (int16_t)dosc_arg(c, kind, 1u),
                               (int16_t)dosc_arg(c, kind, 2u));
        if (q->mode == RUN_COMP) {
            return DOSC_WAIT;
        }
        c->ax = (uint16_t)(w->d >= 0 ? w->comp : -1);           /* the core's; no portraits without a difficulty */
        break;
    case 0x000007FBu: {
        uint16_t a[8];
        unsigned i;
        if (q->mode != RUN_VIEW) {
            break;
        }
        for (i = 0u; i < 8u; i++) {
            a[i] = dosc_arg(c, kind, i);
        }
        pdos_copy_rect(sc_port(r, a[0]), (int16_t)a[1], (int16_t)a[2], a[3], a[4], sc_port(r, a[5]), (int16_t)a[6],
                       (int16_t)a[7]);
        if (c->ip == 0x03BFu && r->m->p98 != 0u) {
            more_restore98(r, c, w->comp);
        }
        break;
    }
    case 0x02380008u: {                             /* box(text, x, y): the chosen row */
        const uint8_t *text = sc_mem(r, dosc_arg(c, kind, 0u));
        int16_t x = (int16_t)dosc_arg(c, kind, 1u);
        int16_t y = (int16_t)dosc_arg(c, kind, 2u);
        int s = c->ip == 0x005Bu ? 0 : c->ip == 0x018Du ? 1 : 2;
        if (q->mode != RUN_VIEW) {
            memcpy(q->text, text, TEXTBUF);
            q->text[TEXTBUF - 1u] = 0u;
            return DOSC_WAIT;
        }
        if (s == w->step && w->phase == PDOS_SP_PAGE) {
            q->boxed = draw_box(r->m, &g.pg, s, text, x, y, q->row);
            return DOSC_WAIT;
        }
        draw_chosen(r->m, &q->tmp, s, text, x, y, s == 0 ? w->r0 : s == 1 ? w->r1 : w->r2);
        c->ax = (uint16_t)(s == 0 ? w->d : s == 1 ? 0 : w->r2);
        break;
    }
    default:
        return SC_OTHER;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static int setup_begin(ScRc *r, PdosMach *m, SetupRun *q, const View *v, int mode)
{
    memset(q, 0, sizeof *q);
    q->v = v;
    q->mode = mode;
    if (!sc_begin(r, m, m->cur, 0, setup_calls, q)) {
        return 0;
    }
    r->buf = D_TEXT;
    r->bufcap = TEXTBUF;
    sc_set(r, D_MOUSE, 0);
    return 1;
}

static int tribe_comp(const View *v)
{
    return v->comp < 2 ? 2 : (v->comp > 6 ? 6 : v->comp);
}

/* the page of `step` for view v, not drawn; 0 when there is no text */
static int build(Page *pg, int step, const View *v)
{
    static const uint16_t from[3] = {0x003Au, 0x012Eu, 0x0309u};
    uint8_t text[TEXTBUF];
    SetupRun q;
    ScRc r;
    uint16_t font = mach()->cur->font;
    text[0] = 0u;
    if (setup_begin(&r, mach(), &q, v, RUN_TEXT)) {
        q.text = text;
        sc_set(&r, D_COMP, tribe_comp(v));
        (void)sc_go(&r, rc_setup, SC_DOVL, from[step]);
        sc_end(&r);
    }
    mach()->cur->font = font;
    return page_of(pg, step, text);
}

/* the competition of the page's row (O5:0198..01B0) */
static int row_comp(int row)
{
    SetupRun q;
    ScRc r;
    if (setup_begin(&r, mach(), &q, &g.v, RUN_COMP)) {
        sc_set(&r, D_COMP, row);
        (void)sc_go(&r, rc_setup, SC_DOVL, 0x0198u);
        sc_end(&r);
    }
    return q.comp;
}

/* the screens from the difficulty's on up to view v, and v's box with the highlight on row: 1 when it is drawn */
static int draw_pages(PdosMach *m, const View *v, int row)
{
    SetupRun q;
    ScRc r;
    int k;
    if (!setup_begin(&r, m, &q, v, RUN_VIEW)) {
        return 0;
    }
    q.row = row;
    k = sc_go(&r, rc_setup, SC_DOVL, 0x0007u);
    if (k == DOSC_STOP && v->step == 2) {                      /* the competition's result screen is there */
        sc_set(&r, D_COMP, tribe_comp(v));
        k = sc_go(&r, rc_setup, SC_DOVL, 0x0309u);
        if (k == DOSC_STOP) {                                  /* the tribe chosen: its plural, the page cleared */
            if (v->r2 >= 0 && v->comp >= 0) {
                r.c.ax = 0u;
                (void)sc_go(&r, rc_setup, SC_DOVL, 0x0458u);
            }
            (void)sc_go(&r, rc_setup, SC_DOVL, 0x062Au);
        }
    }
    sc_end(&r);
    return q.boxed;
}

/* the same two steps for a tribe whose name was typed (O5:0571, 062A) */
static void draw_typed(PdosMach *m, const View *v)
{
    SetupRun q;
    ScRc r;
    if (!setup_begin(&r, m, &q, v, RUN_VIEW)) {
        return;
    }
    sc_set(&r, D_TRIBE, 1);
    sc_set(&r, D_PLURALS + 2u, sc_text(&r, v->tn, strlen((const char *)v->tn)));
    (void)sc_go(&r, rc_setup, SC_DOVL, 0x0571u);
    (void)sc_go(&r, rc_setup, SC_DOVL, 0x062Au);
    sc_end(&r);
}

/* ---- the name pages (extension D5d; SCENES 9.4, 9.5, 10.4) ------------------------------------------------------- */
/* O23:00D6 (leader), 0173 (tribe) and their field O23:0414, 06C1; OPT-GFX-PC98-03: the PC-98's OVL07 08B8, 0974 and
 * OVL23 020A, 06D8, at its own pixels */
typedef struct NameRun {
    int step;
    int draw;                        /* 0: only the field's place is wanted */
    int16_t x, y, max;
} NameRun;

static int name_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    NameRun *q = (NameRun *)r->user;
    uint16_t a[7];
    unsigned i;
    if (kind == DOSC_INT) {                         /* the PC-98's field is in another overlay */
        q->x = (int16_t)dosc_r16(c, c->ss, c->sp);
        q->y = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->sp + 2u));
        q->max = (int16_t)dosc_r16(c, c->ss, (uint16_t)(c->sp + 4u));
        return DOSC_WAIT;
    }
    if (kind != DOSC_FAR) {
        return SC_OTHER;
    }
    for (i = 0u; i < 7u; i++) {
        a[i] = dosc_arg(c, kind, i);
    }
    switch (v) {
    case 0x23740414u:                               /* the field(x, y, length) */
        q->x = (int16_t)a[0];
        q->y = (int16_t)a[1];
        q->max = (int16_t)a[2];
        return DOSC_WAIT;
    case 0x20451E62u:                               /* strcpy: the name into the buffer; the core has it */
    case 0x1AC308BCu:
        break;
    case 0x00000BFAu:                               /* the page's drawing */
    case 0x0182005Cu:
    case 0x032101AAu:
    case 0x124309B8u:
        if (q->draw) {
            return SC_OTHER;
        }
        break;
    case 0x1D050A05u:                               /* outline(x, y, w, h, colour) */
        if (q->draw) {
            pdos_outline(r->cur, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], a[4]);
        }
        break;
    case 0x00000784u:                               /* recolour(port, x, y, w, h, from, to) */
        pdos_recolour(r->cur, (int16_t)a[1], (int16_t)a[2], a[3], a[4], (uint8_t)a[5], (uint8_t)a[6]);
        break;
    case 0x03581ED0u:
        pdos_p98_recolour(r->cur, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (uint8_t)a[5],
                          (uint8_t)a[6]);
        break;
    case 0x03210078u:                               /* the PC-98's text: a cell, or the prompt in DOS's words */
        if (q->step != 0) {
            uint32_t len = 0u;
            const uint8_t *s = pdos_table_str(q->step == 3 ? PDOS_T_NAME_TRIBE : PDOS_T_NAME_LEADER, 0u, &len);
            if (q->draw && s != NULL) {
                sc_text98(r, sc_mem(r, sc_text(r, s, len < PDOS_SETUP_TEXT ? len : PDOS_SETUP_TEXT)), a[1], a[2], a[3]);
            }
        } else {
            int16_t x, y;
            PdosPort p = pdos_p98_at(r->cur, (int16_t)a[1], (int16_t)a[2], &x, &y);
            (void)pdos_text(&p, sc_mem(r, a[0]), x, y, a[3]);
            r->cur->colour = p.colour;
            r->cur->style = p.style;
        }
        break;
    case 0x00DC01E5u:
        c->ax = (uint16_t)(2 * pdos_char_width((int)a[0], (int)(a[1] & 0xFFu)));
        break;
    default:
        return SC_OTHER;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static int name_begin(ScRc *r, NameRun *q, PdosMach *m, int step, int draw)
{
    static const uint16_t word[4] = {0xC330u, 0x7BE2u, 0xBBF0u, 0x9CF2u};
    int i;
    memset(q, 0, sizeof *q);
    q->step = step;
    q->draw = draw;
    if (!sc_begin(r, m, m->cur, 0, name_calls, q)) {
        return 0;
    }
    if (m->p98) {
        sc_edition(r, 1);
        for (i = 0; i < 4; i++) {                              /* BASE.PIC's colours of OVL07 002D's words */
            sc_set(r, word[i], pdos_menubox_p98_word(PDOS_P98W_SETUP, i) & 0x0F);
        }
    }
    r->buf = (uint16_t)(m->p98 ? N_TEXT : D_TEXT);
    r->bufcap = TEXTBUF;
    return 1;
}

/* the page's box and prompt, or only the field's place and length */
static void name_box(int step, int draw)
{
    PdosMach *m = mach();
    NameRun q;
    ScRc r;
    if (!name_begin(&r, &q, m, step, draw)) {
        return;
    }
    if (m->p98) {
        (void)sc_go(&r, rc_setup98, SC_NOVL, step == 3 ? 0x0981u : 0x08C1u);
    } else {
        (void)sc_go(&r, rc_name, SC_DOVL, step == 3 ? 0x0179u : 0x00D6u);
    }
    sc_end(&r);
    g.f.at_x = q.x;
    g.f.at_y = q.y;
    g.f.at_max = q.max;
}

/* the core's text as cells (each byte folded, B 10.4), the caret's cell, the capacity (B 11.2: the DOS max, the
 * EDIT limit when smaller, grown to the cells + 1 up to PDOS_NAME_ROOM) and the first cell shown (the caret's cell
 * in view) */
static void field_layout(int step)
{
    Field *f = &g.f;
    size_t len = strlen(f->text);
    size_t i;
    int n = 0;
    int caret = -1;
    int cap;
    name_box(step, 0);
    cap = f->at_max;                                           /* the DOS max of the page's field */
    for (i = 0u; i < len; i++) {
        const char *fb = pdos_fold_byte((uint8_t)f->text[i]);
        if ((int)i == (int)f->caret) {
            caret = n;
        }
        while (*fb != '\0' && n < CELLS_MAX) {
            f->cell[n++] = (uint8_t)*fb++;
        }
    }
    if (caret < 0) {
        caret = n;                                             /* the caret after the text */
    }
    if (f->limit != 0u && (int)f->limit < cap) {
        cap = (int)f->limit;
    }
    if (n + 1 > cap) {
        int room = mach()->p98 ? PDOS_NAME98_ROOM : PDOS_NAME_ROOM;
        cap = n + 1 > room ? room : n + 1;
    }
    if (cap < 1) {
        cap = 1;
    }
    f->cells = (int16_t)n;
    f->caret_cell = (int16_t)caret;
    f->n = (int16_t)cap;
    if (caret < f->first) {
        f->first = (int16_t)caret;
    }
    if (caret >= f->first + cap) {
        f->first = (int16_t)(caret - cap + 1);
    }
    if (f->first > n + 1 - cap) {
        f->first = (int16_t)(n + 1 - cap > 0 ? n + 1 - cap : 0);
    }
}

/* O23:041B..0462: the field and its outline for n cells, the port's background; the PC-98's OVL23 0217..025D */
static void field_frame(int n)
{
    PdosMach *m = mach();
    NameRun q;
    ScRc r;
    int a[3];
    a[0] = g.f.at_x;
    a[1] = g.f.at_y;
    a[2] = n;
    if (name_begin(&r, &q, m, 0, 1)) {
        (void)sc_call(&r, m->p98 ? rc_field98 : rc_field, m->p98 ? SC_NOVL : SC_DOVL, m->p98 ? 0x020Au : 0x0414u, 3, a);
        sc_end(&r);
    }
}

/* O23:06C1(x, y, n), the PC-98's OVL23 06D8: each cell filled and its character in it, the caret's cell recording the
 * cursor's x and width.  Cells after the text are spaces (DOS pads the field). */
static void field_cells(PdosPort *p)
{
    PdosMach *m = mach();
    Field *f = &g.f;
    NameRun q;
    ScRc r;
    int a[3];
    int i;
    p->font = SETUP_FONT;
    p->style = 1u;                                             /* opaque: R:0182:005C left it so */
    p->bg = (uint16_t)(m->p98 ? pdos_menubox_p98_word(PDOS_P98W_SETUP, 0) & 0x0Fu : (unsigned)NAME_GROUND);
    f->cur_w = 0;
    if (!name_begin(&r, &q, m, 0, 1)) {
        return;
    }
    for (i = 0; i < f->n && i < TEXTBUF - 1; i++) {
        int k = f->first + i;
        *sc_mem(&r, (uint16_t)(r.buf + (unsigned)i)) = k < f->cells ? f->cell[k] : (uint8_t)' ';
    }
    *sc_mem(&r, (uint16_t)(r.buf + (unsigned)i)) = 0u;
    a[0] = f->at_x;
    a[1] = f->at_y;
    a[2] = f->n;
    sc_set(&r, m->p98 ? N_CARET : D_CARET, f->caret_cell - f->first);
    if (m->p98) {
        sc_set(&r, N_CUR_X, 2 * f->cur_x);
        (void)sc_call(&r, rc_field98, SC_NOVL, 0x06D8u, 3, a);
        f->cur_x = (int16_t)(sc_get(&r, N_CUR_X) / 2);
        f->cur_w = (int16_t)(sc_get(&r, N_CUR_W) / 2);
    } else {
        sc_set(&r, D_CUR_X, f->cur_x);
        sc_set(&r, D_CUR_W, 0);
        (void)sc_call(&r, rc_field, SC_DOVL, 0x06C1u, 3, a);
        f->cur_x = (int16_t)sc_get(&r, D_CUR_X);
        f->cur_w = (int16_t)sc_get(&r, D_CUR_W);
    }
    sc_end(&r);
}

/* the whole name box (the page's first draw, or a smaller capacity: the old outline goes with the box) */
static void name_page(PdosPort *p, int step)
{
    Field *f = &g.f;
    name_box(step, 1);
    field_frame(f->n);
    field_cells(p);
    f->drawn_n = f->n;
    f->cur_on = 0u;
}

/* O23:04B9..0518, the PC-98's OVL23 02C5..0313: the cursor cell recoloured (on) or back (off) */
static void cursor_set(int on)
{
    Field *f = &g.f;
    PdosMach *m;
    NameRun q;
    ScRc r;
    on = on != 0;
    if (on == (int)f->cur_on) {
        return;
    }
    if (f->drawn_n == 0 || f->cur_w <= 0) {
        f->cur_on = 0u;
        return;
    }
    m = mach();
    if (name_begin(&r, &q, m, 0, 1)) {
        sc_setloc(&r, 8, f->at_y);
        sc_set(&r, m->p98 ? N_CUR_X : D_CUR_X, m->p98 ? 2 * f->cur_x : f->cur_x);
        sc_set(&r, m->p98 ? N_CUR_W : D_CUR_W, m->p98 ? 2 * f->cur_w : f->cur_w);
        r.c.si = (uint16_t)(f->at_y + (m->p98 ? 2 : 1));      /* as the first of the two left it */
        if (m->p98) {
            (void)sc_go(&r, rc_field98, SC_NOVL, on ? 0x02C5u : 0x02F9u);
        } else {
            (void)sc_go(&r, rc_field, SC_DOVL, on ? 0x04B9u : 0x04EAu);
        }
        sc_end(&r);
    }
    f->cur_on = (uint8_t)on;
    pdos_compose_note_n_drawn();
}

/* the replay of the DOS screens up to view v (the results drawn so far), then v's box with the highlight on row;
 * returns 1 when v's box is drawn (phase PAGE) */
static int draw_view(const View *v, int row)
{
    PdosMach *m = mach();
    if (v->phase == PDOS_SP_TEXT) {                            /* D5d: a name page over the screen DOS shows */
        View b = *v;
        memset(b.tn, 0, sizeof b.tn);
        b.custom = 0u;
        b.step = 2u;
        if (v->step == 3 || v->custom) {
            b.phase = PDOS_SP_PAGE;                            /* the tribe page as "Custom." left it (O5:049E) */
            (void)draw_view(&b, g.cbar);                       /* D5cR: its bar where the DOS -1 left it */
            if (v->step == 4) {
                draw_typed(m, v);
            }
        } else {
            b.phase = PDOS_SP_RESULT;                          /* the tribe's result screen (O5:0587, O5:0645) */
            (void)draw_view(&b, -1);
        }
        name_page(m->cur, v->step);                            /* O23:0173 / O23:00D6 */
        return 0;
    }
    return draw_pages(m, v, row);
}

/* ---- the view ------------------------------------------------------------------------------------------------- */
static int same_page(const View *a, const View *b)
{
    if (a->phase != b->phase || a->step != b->step) {
        return 0;
    }
    if (a->phase == PDOS_SP_TEXT) {
        return memcmp(a, b, sizeof *a) == 0;                   /* D5d: every view from base_view (memset) */
    }
    if ((a->step >= 1 || a->phase == PDOS_SP_RESULT) && (a->d != b->d || a->r0 != b->r0)) {
        return 0;
    }
    if ((a->step >= 2 || (a->step == 1 && a->phase == PDOS_SP_RESULT)) && (a->comp != b->comp || a->r1 != b->r1)) {
        return 0;
    }
    if (a->step == 2 && a->phase == PDOS_SP_RESULT && a->r2 != b->r2) {
        return 0;
    }
    return 1;                                                  /* D5cR: the added rows' texts are not drawn */
}

static const char *page_addr(int step)
{
    return step == 0 ? "O5:003A" : step == 1 ? "O5:012E" : "O5:0309";
}

static const char *result_addr(int step)
{
    return step == 0 ? "O5:00C0" : step == 1 ? "O5:01C6" : "O5:0587";
}

/* page 0 to view w with the highlight on row (C.7.2's rule: the core's selection, or the box's own row) */
static void show(const View *w, int row, uint64_t t_us)
{
    int same = g.drawn && same_page(w, &g.v);
    if (same) {
        g.v = *w;   /* D5cR: no added row, so the core's Go Back and Custom. texts and state are kept, not drawn */
    }
    if (!same) {
        int boxed;
        g.v = *w;
        boxed = draw_view(w, row);
        g.drawn = 1u;
        g.boxed = (uint8_t)(w->phase == PDOS_SP_PAGE && boxed);
        if (w->phase == PDOS_SP_PAGE && !boxed) {
            pdos_diag_note(PDOS_DIAG_TABLE);                   /* the store lacks a page string: shown without a box */
        }
        pdos_compose_note_n_drawn();
        if (w->phase == PDOS_SP_PAGE) {
            slog("setup_page", page_addr(w->step), (int32_t)w->step * 256 + (boxed ? g.pg.box.sel : -1), t_us);
        } else if (w->phase == PDOS_SP_TEXT) {
            slog("setup_name", w->step == 3 ? "O23:0173" : "O23:00D6", (int32_t)w->step * 256 + w->custom, t_us);
        } else {
            slog("setup_result", result_addr(w->step),
                 (int32_t)w->step * 256 + (w->step == 0 ? w->d : w->step == 1 ? w->comp : w->r2), t_us);
        }
        return;
    }
    if (g.boxed && row != g.pg.box.sel && row >= -1 && row < g.pg.box.nitems) {
        pdos_menubox_select(mach()->cur, &g.pg.box, row);      /* R:1D05:0238..0332 */
        slog("setup_row", "R:1D05:0238", row, t_us);
    }
}

static void base_view(View *w, int phase, int step)
{
    memset(w, 0, sizeof *w);
    w->phase = (uint8_t)phase;
    w->step = (uint8_t)step;
    w->d = g.d;
    w->r0 = g.r0;
    w->comp = g.comp;
    w->r1 = g.r1;
    w->r2 = g.r2;
    w->gb_dis = (uint8_t)(step == 0);
    core_text(w->gb, g.q_valid ? g.ctl.goback_text : NULL, pdos_setup_goback_text);
    core_text(w->cu, g.q_valid ? g.ctl.item0_text : NULL, pdos_setup_custom_text);
}

/* the preparation and the page (B 11.5), the view active from here */
static void page_at(PdosMach *m, int step, int row, uint64_t t_us)
{
    View w;
    if (m != NULL) {
        g.m = m;
    }
    load_diffs(mach());                                        /* R:01A8:08A8 */
    if (step < 0 || step > 2) {
        step = 0;
    }
    g.active = 1u;
    g.want_phase = PDOS_SP_PAGE;
    g.want_step = (uint8_t)step;
    g.view_row = (int8_t)row;
    base_view(&w, PDOS_SP_PAGE, step);
    g.drawn = 0u;
    show(&w, row, t_us);
}

void pdos_setup_page(PdosMach *m, int step, int row)
{
    page_at(m, step, row, 0u);
}

const PdosMenuBox *pdos_ui_box(int id)
{
    if (id != PDOS_BOX_SETUP || !pdos_setup_shown() || g.v.phase != PDOS_SP_PAGE || !g.boxed) {
        return NULL;
    }
    return &g.pg.box;
}

/* ---- the profile and the sequencer ------------------------------------------------------------------------------ */
static void idle(void)
{
    g.active = 0u;
    g.drawn = 0u;
    g.boxed = 0u;
    g.text_active = 0u;
    g.core_ready = 0u;
    g.cbar = 0;
    g.want_phase = PDOS_SP_NONE;
    g.want_step = 0u;
    g.view_row = 0;
    g.d = g.r0 = g.comp = g.r1 = g.r2 = -1;
    g.q_valid = 0u;
    g.q_dlg = 0u;
    memset(&g.ctl, 0, sizeof g.ctl);
    g.custom = 0u;
    memset(g.tn, 0, sizeof g.tn);
    memset(&g.f, 0, sizeof g.f);
}

void pdos_setup_reset(void)
{
    idle();
    g.ndlg = 0;
    g_movie = 0u;                                              /* D5f */
    g.text_diffs = 0u;
    g.diffs = 0u;
    pdos_init_reset();                                         /* D5d: dialog 151's view */
    pdos_fx_reset();                                           /* D5d: the effects' ordinals (the profile's reset) */
    if (pdos_shadow_hooks("setup", &g_hooks, NULL) < 0) {
        pdos_diag_note(PDOS_DIAG_MACRO_CONFIG);                /* no owner free (7.5: at most 4) */
    }
}

void pdos_setup_abandon(void)
{
    idle();
    pdos_init_abandon();                                       /* D5d */
}

int pdos_setup_shown(void)
{
    return g.active && g.drawn;                                /* D5d: the name pages are shown too */
}

#if CIV_OBSERVER
static void copy_text(char *dst, const char *src)
{
    size_t n = strlen(src);
    if (n > PDOS_SETUP_TEXT - 1u) {
        n = PDOS_SETUP_TEXT - 1u;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int def_query(uint16_t dlg, PdosSetupCtl *out)
{
    uint16_t h;
    int found = 0;
    memset(out, 0, sizeof *out);
    for (h = w16q_wnd_first(dlg); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (!w16q_wnd(h, &w)) {
            continue;
        }
        if (w.id == ID_GOBACK) {
            out->goback = h;
            out->goback_enabled = w.enabled;
            copy_text(out->goback_text, w.text);
            found = 1;
        } else if (w.id == ID_ITEM0) {
            copy_text(out->item0_text, w.text);
        }
    }
    return found;
}
#endif

static int query(uint16_t dlg, PdosSetupCtl *out)
{
    if (g_q != NULL) {
        memset(out, 0, sizeof *out);
        return g_q(dlg, out);
    }
#if CIV_OBSERVER
    return def_query(dlg, out);
#else
    (void)dlg;
    memset(out, 0, sizeof *out);
    return 0;
#endif
}

/* extension D5d: the core's EDIT control 450 */
#if CIV_OBSERVER
static int def_edit(uint16_t h, PdosSetupEdit *out)
{
    W16qEdit e;
    memset(out, 0, sizeof *out);
    if (!w16q_edit(h, &e)) {
        return 0;
    }
    out->caret = e.caret;
    out->limit = e.limit;
    out->len = e.len;
    memcpy(out->text, e.text, sizeof out->text < sizeof e.text ? sizeof out->text : sizeof e.text);
    out->text[sizeof out->text - 1u] = '\0';
    return 1;
}
#endif

static int edit_query(uint16_t h, PdosSetupEdit *out)
{
    if (g_eq != NULL) {
        memset(out, 0, sizeof *out);
        return g_eq(h, out);
    }
#if CIV_OBSERVER
    return def_edit(h, out);
#else
    (void)h;
    memset(out, 0, sizeof *out);
    return 0;
#endif
}

/* the core's EDIT at a core point when it changed (another window, an OBS_FOCUS / OBS_EDIT event, or not read yet):
 * 1 when its text, caret or limit differ from the field's */
static int field_read(const PdosCore *c, int step, int core_point)
{
    Field *f = &g.f;
    PdosSetupEdit e;
    if (!core_point || c->edit_wnd == 0u || !c->text_active) {
        return 0;
    }
    if (f->valid && c->edit_wnd == f->edit && c->edit_events == f->events) {
        return 0;
    }
    f->edit = c->edit_wnd;
    f->events = c->edit_events;
    if (!edit_query(c->edit_wnd, &e)) {
        return 0;
    }
    e.text[sizeof e.text - 1u] = '\0';
    if (f->valid && strcmp(f->text, e.text) == 0 && f->caret == e.caret && f->limit == e.limit) {
        return 0;
    }
    memcpy(f->text, e.text, sizeof f->text);
    f->caret = e.caret;
    f->limit = e.limit;
    f->valid = 1u;
    if (step == 3) {                                           /* the typed tribe name, for step 4's plural */
        (void)pdos_fold((const uint8_t *)f->text, strlen(f->text), g.tn, sizeof g.tn);
    }
    return 1;
}

/* a name page (D5d): drawn when new, its field redrawn when the core's EDIT changes (O23:06C1 after each key), the
 * cursor per pdos_fx's blink while the core's text page runs at the page's step */
static void text_follow(const PdosCore *c, const View *w, uint64_t t_us, int core_point)
{
    Field *f = &g.f;
    int fresh = !(g.drawn && same_page(w, &g.v));
    int changed;
    int restart = 0;
    if (fresh) {
        memset(f, 0, sizeof *f);
        pdos_blink_restart(&f->blink, t_us);                   /* the page's first draw shows the cursor */
        f->bevents = c->edit_events;
    }
    changed = field_read(c, w->step, core_point);
    if (c->edit_events != f->bevents) {                        /* C.9: an OBS_FOCUS / OBS_EDIT event */
        f->bevents = c->edit_events;
        pdos_blink_restart(&f->blink, c->edit_t_us != 0u && c->edit_t_us <= t_us ? c->edit_t_us : t_us);
        restart = 1;
    }
    if (fresh) {
        field_layout(w->step);
        show(w, -1, t_us);
    } else if (changed) {
        int16_t n0 = f->drawn_n;
        PdosPort *p = mach()->cur;
        cursor_set(0);                                         /* DOS reads a key with the cursor off */
        field_layout(w->step);
        if (f->n < n0) {
            name_page(p, w->step);                             /* a smaller field: the box again */
        } else {
            if (f->n != n0) {
                field_frame(f->n);
                f->drawn_n = f->n;
            }
            field_cells(p);                                    /* O23:0691 -> O23:06C1 */
        }
        pdos_compose_note_n_drawn();
        slog("setup_field", "O23:06C1", f->caret_cell, t_us);
    } else if (restart) {
        cursor_set(0);
    }
    cursor_set(c->text_active && c->setup_step == w->step && pdos_blink_on(&f->blink, t_us));
}

static int core_ready_at(const PdosCore *c, int step)
{
    return c->mz_active && c->mz_ready && c->mz_kind == PDOS_MZ_SETUP && c->mz_sel >= 0 && c->setup_step == step;
}

/* the view the flow asks for, drawn (C.8.7, C.11.4) */
static void follow(const PdosCore *c, uint64_t t_us, int core_point)
{
    View w;
    int row = -1;
    int step;
    if (c->setup_mz_exits != g.exits) {                        /* a setup MenuZ returned (ra 10E8:0528) */
        int r = c->setup_mz_result;
        int s = c->setup_mz_step;
        g.exits = c->setup_mz_exits;
        if (s == 2 && r >= 0) {
            g.custom = (uint8_t)(r == 0);                      /* D5d: the name pages' background */
            if (r == 0) {
                g.r2 = -1;
                /* D5cR: the bar the DOS -1 (Escape, a release outside the box) left on the tribe page */
                g.cbar = (int8_t)(g.boxed && g.v.phase == PDOS_SP_PAGE && g.v.step == 2 && g.pg.box.sel >= 0
                                      ? g.pg.box.sel
                                      : 0);
            }
        }
        if (r >= 0 && s <= 2 && !(s == 2 && r == 0)) {         /* a choice; Go Back and Escape: -1; Custom.: item 0 */
            if (s == 0) {
                g.d = (int8_t)(r > 4 ? 4 : r);                 /* the core's item r is the DOS level r */
                g.r0 = g.d;
            } else if (s == 1) {
                g.comp = (int8_t)row_comp(r);
                g.r1 = (int8_t)r;
            } else {
                g.r2 = (int8_t)(r - 1);                        /* the core's item r is DOS row r - 1 */
            }
            g.want_phase = PDOS_SP_RESULT;
            g.want_step = (uint8_t)s;
        }
    }
    if (c->scene == PDOS_CS_SETUP && c->mz_active && c->mz_ready && c->mz_kind == PDOS_MZ_SETUP && c->mz_sel >= 0 &&
        c->setup_step <= 2) {
        if (core_point && (!g.q_valid || c->mz_dlg != g.q_dlg || c->setup_mz_exits != g.q_exits)) {
            g.q_dlg = c->mz_dlg;
            g.q_exits = c->setup_mz_exits;
            g.q_valid = (uint8_t)(c->mz_dlg != 0u && query(c->mz_dlg, &g.ctl));
        }
        if (c->setup_step == 2 && c->mz_items >= 7u) {
            int comp = ((int)c->mz_items - 3) / 2;             /* "Custom." and two names per civilization */
            if (comp >= 2 && comp <= 6) {
                g.comp = (int8_t)comp;                         /* the core's list rules the rows */
            }
        }
        g.want_phase = PDOS_SP_PAGE;
        g.want_step = c->setup_step;
    } else if (c->scene == PDOS_CS_SETUP && c->text_active && (c->setup_step == 3u || c->setup_step == 4u)) {
        g.want_phase = PDOS_SP_TEXT;                           /* D5d: RunTextInputDialog (C.11.4) */
        g.want_step = c->setup_step;
    }
    if (g.want_phase == PDOS_SP_NONE) {
        return;
    }
    step = g.want_step;
    base_view(&w, g.want_phase, step);
    if (g.want_phase == PDOS_SP_TEXT) {
        g.core_ready = 0u;
        w.custom = (uint8_t)(step == 3 || g.custom);
        if (step == 4 && g.custom) {
            memcpy(w.tn, g.tn, sizeof w.tn);
        }
        text_follow(c, &w, t_us, core_point);
        return;
    }
    if (g.want_phase == PDOS_SP_PAGE) {
        g.core_ready = (uint8_t)core_ready_at(c, step);
        if (g.core_ready) {
            w.gb_dis = (uint8_t)(c->mz_goback == 0 || (c->mz_goback < 0 && step == 0));
        } else if (g.drawn && g.v.phase == PDOS_SP_PAGE && g.v.step == step) {
            w.gb_dis = g.v.gb_dis;                             /* the core's MenuZ gone: the row as it was */
        }
        if (g.drawn && g.v.phase == PDOS_SP_PAGE && g.v.step == step && !g.core_ready) {
            row = g.pg.box.sel;                                /* the page stays as it is */
        } else {
            Page tmp;
            row = g.core_ready && build(&tmp, step, &w) ? row_of_item(&tmp, c->mz_sel) : g.view_row;
            if (g.core_ready && row < 0) {
                /* D5cR: the core's selection has no DOS row (the tribe page's Custom., item 0, the core's
                   preselection): the bar stays where it is, else on the first row, where R:1D05:0031 starts it */
                row = g.drawn && g.boxed && g.v.phase == PDOS_SP_PAGE && g.v.step == step && g.pg.box.sel >= 0
                          ? g.pg.box.sel
                          : 0;
            }
        }
    } else {
        g.core_ready = 0u;
    }
    show(&w, row, t_us);
}

void pdos_setup_handover(const PdosCore *c, uint64_t t_us)
{
    if (c->scene != PDOS_CS_BIRTH && c->scene != PDOS_CS_SETUP) {
        return;                                                /* the core already in play: no setup to show */
    }
    idle();
    g.exits = c->setup_mz_exits;
    g.text_active = c->text_active;
    page_at(pdos_mn(), 0, 0, t_us);                            /* C.8.7: SETUP_PAGE(0, row 0) */
    follow(c, t_us, 0);                                        /* the core's state takes over (B 11.5) */
}

void pdos_setup_sync(const PdosCore *c, uint64_t t_us, int core_point)
{
    if (pdos_init_sync(c, t_us, core_point)) {                 /* D5d: dialog 151 (O5:0657) */
        if (g.active) {
            idle();                                            /* the DOS program left its setup screens */
        }
        return;
    }
    if (!g.active) {
        return;
    }
    if (c->scene != PDOS_CS_BIRTH && c->scene != PDOS_CS_SETUP) {
        idle();                                                /* play (RunNewGameSetup's exit) or another scene */
        return;
    }
    g.text_active = c->text_active;
    follow(c, t_us, core_point);
}

/* ---- the adapters --------------------------------------------------------------------------------------------- */
int pdos_setup_phase(void)
{
    return pdos_setup_shown() ? (int)g.v.phase : PDOS_SP_NONE;
}

int pdos_setup_step(void)
{
    return g.v.step;
}

const int8_t *pdos_setup_row_items(int *n, int *ncore)
{
    if (pdos_ui_box(PDOS_BOX_SETUP) == NULL) {
        if (n != NULL) {
            *n = 0;
        }
        if (ncore != NULL) {
            *ncore = 0;
        }
        return NULL;
    }
    if (n != NULL) {
        *n = g.pg.box.nitems < PDOS_SETUP_LINES ? g.pg.box.nitems : PDOS_SETUP_LINES;
    }
    if (ncore != NULL) {
        *ncore = g.pg.ncore;
    }
    return g.pg.rmap;
}

int pdos_setup_view_row(int row, uint64_t t_us)
{
    if (pdos_ui_box(PDOS_BOX_SETUP) == NULL || g.core_ready || row < 0 || row >= g.pg.box.nitems ||
        row >= PDOS_SETUP_LINES || g.pg.rmap[row] < 0 || row == g.pg.box.sel) {
        return 0;
    }
    if (row < 16 && (g.pg.box.disabled & (1u << row)) != 0u) {
        return 0;
    }
    g.view_row = (int8_t)row;
    pdos_menubox_select(mach()->cur, &g.pg.box, row);
    slog("setup_row", "R:1D05:0238", row, t_us);
    return 1;
}

uint16_t pdos_setup_goback_wnd(void)
{
    return g.q_valid ? g.ctl.goback : 0u;
}

int pdos_setup_name_field(PdosNameField *out)
{
    memset(out, 0, sizeof *out);
    if (!pdos_setup_shown() || g.v.phase != PDOS_SP_TEXT) {
        return 0;
    }
    out->n = g.f.n;
    out->first = g.f.first;
    out->caret = g.f.caret_cell;
    out->cells = g.f.cells;
    out->cur_x = g.f.cur_x;
    out->cur_w = g.f.cur_w;
    out->cur_on = g.f.cur_on;
    return 1;
}
