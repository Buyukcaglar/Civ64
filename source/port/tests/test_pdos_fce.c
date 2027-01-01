/*
 * test_pdos_fce.c - extension FCE (docs/ext-FCE-record.md): the DOS adapter's Escape on the core's list, modal and
 * name dialogs (present/dos/pdos_fce.c and its hunk in pdos_adapt.c), over the real dialog manager (platform/w16) and
 * the game's own dialog templates (the user's civ.exe; no DOS byte):
 * - DIALOG 131 (Find City) shown with the focus on its list: pdos_fce_dialog names it; pdos_adapt_filter makes one
 *   HOST_EV_CHAR 1Bh marked PI_CHAR_TO_DIALOG with the dialog's window in x (frame 0, the press's scan) from a new
 *   Escape press on frame 2 (the A canvas) and on frame 1 (the N canvas), consumes the press's repeats on both
 *   frames and passes its release (HOST_EV_KEYUP 1Bh, frame 0); another key passes;
 * - with Alt or Ctrl held, with the list hidden (a Civilopedia list showing an entry), with a control 2, with the
 *   dialog disabled or not active: none (Escape passes as before);
 * - DIALOG 130 with a LISTBOX 103 created as RunListBoxDialog creates it (1098:1AB5) is named; DIALOG 130 without
 *   it (the Civilopedia entry page) is not; DIALOG 140 (the production list) is named; DIALOG 137 (the city name)
 *   is named, with its EDIT 103 shown, and the adapter makes its character; with the EDIT hidden it is not; every
 *   other template the game opens (129, 135, 136, 139, 141..143, 145..149, 151, 666) and 133 and 138 are not, nor
 *   DIALOG 144 (also with an EDIT 450 as RunTextInputDialog's, 1220:1813); 150, 999 and 2000, which no code opens,
 *   are left out (their controls are not w16's or this test's);
 * - without CIV_OBSERVER nothing is named (pdos_fce_dialog 0): Escape on DIALOG 131 passes.
 * Usage: test_pdos_fce <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_dispatch.h"
#include "../platform/w16/clock.h"
#include "../platform/w16/host.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "../present/dos/pdos_adapt.h"
#include "../present/dos/pdos_fce.h"
#include "../present/input.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define PROC_CODE 0xFF000140u        /* fce_wndproc (WNDPROC class) */
#define DLG_CODE 0xFF000144u         /* fce_dlgproc (DLGPROC class) */
#define HINST 0x1422u
#define CLS_OFF 0x40u
#define TITLE_OFF 0x60u
#define WC_OFF 0x80u

static uint16_t g_sel;
#define BUF(off) VM_PTR(g_sel, (uint16_t)(off))

static int16_t fce_dlgproc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wp, int32_t lp)
{
    (void)ra;
    (void)hwnd;
    (void)msg;
    (void)wp;
    (void)lp;
    cpu.sp = (uint16_t)(cpu.sp + 10u);        /* pascal */
    return 0;
}

/* CIVDIALOG windows as CivDialogProc (1098:1838): DefDlgProc */
static int32_t fce_wndproc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wp, int32_t lp)
{
    int32_t r;
    (void)ra;
    r = w16_wnd_class_is(hwnd, "CIVDIALOG") ? w16_DefDlgProc(hwnd, msg, wp, lp) : w16_DefWindowProc(hwnd, msg, wp, lp);
    cpu.sp = (uint16_t)(cpu.sp + 10u);
    return r;
}

static void put_str(uint32_t off, const char *s)
{
    mem_write_bytes(BUF(off), s, (uint32_t)strlen(s) + 1u);
}

static void reg_class(const char *name)
{
    vptr_t wc = BUF(WC_OFF);
    put_str(CLS_OFF, name);
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 8u), 0x1Eu);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    (void)w16_RegisterClass(wc);
}

static void pump(void)
{
    int k;
    for (k = 0; k < 400 && w16_PeekMessage(BUF(0x100u), 0u, 0u, 0u, 1u); k++) {
        (void)w16_TranslateMessage(BUF(0x100u));
        (void)w16_DispatchMessage(BUF(0x100u));
    }
}

static void fresh(void)
{
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_reset();
    reg_class("CIVDIALOG");
    reg_class("RandomUser");
    reg_class("Region");                      /* DIALOG 143's regions */
    reg_class("FceWnd");
    put_str(TITLE_OFF, "");
    pdos_adapt_reset();
}

static uint16_t open_dialog(uint16_t id)
{
    uint16_t d = w16_CreateDialog(HINST, (vptr_t)(uint32_t)id, 0u, DLG_CODE);
    (void)w16_ShowWindow(d, 1);
    pump();
    return d;
}

#if CIV_OBSERVER
/* a child of the dialog: class cls ("LISTBOX" or the test class), id, shown */
static uint16_t child(uint16_t dlg, const char *cls, uint16_t id, uint32_t style)
{
    put_str(CLS_OFF, cls);
    return w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), 0x40000000u | 0x10000000u | style, 20, 20, 100, 60, dlg,
                            id, HINST, 0u);
}
#endif

static HostEvent key(uint16_t type, uint16_t vk, uint16_t scan, uint8_t frame)
{
    HostEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.vk = vk;
    e.scan = scan;
    e.frame = frame;
    return e;
}

#if CIV_OBSERVER
/* the press's release as the core's: HOST_EV_KEYUP 1Bh on frame 0 */
static int is_release(const HostEvent *e)
{
    return e->type == HOST_EV_KEYUP && e->vk == 0x1Bu && e->scan == 0x01u && e->frame == PI_FRAME_WINDOWS;
}
#endif

/* a key event of that type and VK on frame 0 (passed as the core's) */
static int is_key(const HostEvent *e, uint16_t type, uint16_t vk)
{
    return e->type == type && e->vk == vk && e->frame == PI_FRAME_WINDOWS;
}

/* the filter stage's events for one key event */
static int filt(uint16_t type, uint16_t vk, uint16_t scan, uint8_t frame, HostEvent *out)
{
    HostEvent e = key(type, vk, scan, frame);
    return pdos_adapt_filter(&e, out, PI_MAX_OUT);
}

static int is_mark(const HostEvent *e, uint16_t dlg)
{
    return e->type == HOST_EV_CHAR && e->ch == 0x1Bu && e->scan == 0x01u && e->buttons == PI_CHAR_TO_DIALOG &&
           (uint16_t)e->x == dlg && e->y == 0 && e->vk == 0u && e->frame == PI_FRAME_WINDOWS;
}

#if CIV_OBSERVER
static void test_find_city(void)
{
    HostEvent out[PI_MAX_OUT];
    uint16_t dlg;
    uint16_t lb;
    uint16_t c2;
    uint16_t top;
    int n;
    fresh();
    dlg = open_dialog(131u);
    lb = w16_GetDlgItem(dlg, 103);
    (void)w16_SetFocus(lb);
    CHECK(dlg != 0u && lb != 0u && w16_wnd_active() == dlg && pdos_fce_dialog() == dlg,
          "FCE: DIALOG 131 shown and active, its list 103 focused: named (%04X, active %04X)", dlg, w16_wnd_active());
    /* frame 2 (the A canvas: the play screen's dialogs) */
    n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    CHECK(n == 1 && is_mark(&out[0], dlg),
          "FCE: Escape on frame 2: one HOST_EV_CHAR 1Bh, PI_CHAR_TO_DIALOG, x the dialog (n %d)", n);
    n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    CHECK(n == 0, "FCE: its repeat is consumed (n %d)", n);
    n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_N, out);
    CHECK(n == 0, "FCE: its repeat on frame 1 is consumed too (n %d)", n);
    n = filt(HOST_EV_KEYUP, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    CHECK(n == 1 && is_release(&out[0]), "FCE: its release is the core's (n %d)", n);
    /* frame 1 (the N canvas) */
    n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_N, out);
    CHECK(n == 1 && is_mark(&out[0], dlg), "FCE: Escape on frame 1: the same (n %d)", n);
    n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_N, out);
    CHECK(n == 0, "FCE: its repeat is consumed (n %d)", n);
    n = filt(HOST_EV_KEYUP, 0x1Bu, 0x01u, PDOS_EVF_N, out);
    CHECK(n == 1 && is_release(&out[0]), "FCE: its release is the core's (n %d)", n);
    /* another key; Escape with Ctrl or Alt held: passed as before (frame 2), no character */
    n = filt(HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, PDOS_EVF_A, out);
    CHECK(n == 1 && is_key(&out[0], HOST_EV_KEYDOWN, 0x0Du), "FCE: Return passes (n %d)", n);
    (void)filt(HOST_EV_KEYUP, 0x0Du, 0x1Cu, PDOS_EVF_A, out);
    (void)filt(HOST_EV_KEYDOWN, 0x11u, 0x1Du, PDOS_EVF_A, out);
    n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    CHECK(n == 1 && is_key(&out[0], HOST_EV_KEYDOWN, 0x1Bu), "FCE: Ctrl+Escape passes, no character (n %d)", n);
    (void)filt(HOST_EV_KEYUP, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    (void)filt(HOST_EV_KEYUP, 0x11u, 0x1Du, PDOS_EVF_A, out);
    (void)filt(HOST_EV_KEYDOWN, 0x12u, 0x38u, PDOS_EVF_A, out);
    n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    CHECK(n == 1 && is_key(&out[0], HOST_EV_KEYDOWN, 0x1Bu), "FCE: Alt+Escape passes, no character (n %d)", n);
    (void)filt(HOST_EV_KEYUP, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    (void)filt(HOST_EV_KEYUP, 0x12u, 0x38u, PDOS_EVF_A, out);
    /* the list hidden (a Civilopedia list while it shows an entry, 1098:1C75): Escape passes as before */
    (void)w16_ShowWindow(lb, 0);
    n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    CHECK(pdos_fce_dialog() == 0u && n == 1 && is_key(&out[0], HOST_EV_KEYDOWN, 0x1Bu),
          "FCE: the list hidden: none, Escape passes (n %d)", n);
    (void)filt(HOST_EV_KEYUP, 0x1Bu, 0x01u, PDOS_EVF_A, out);
    (void)w16_ShowWindow(lb, 5);
    CHECK(pdos_fce_dialog() == dlg, "FCE: shown again: named");
    /* a control 2: IsDialogMessage's IDCANCEL would reach it */
    c2 = child(dlg, "FceWnd", 2u, 0u);
    CHECK(c2 != 0u && pdos_fce_dialog() == 0u, "FCE: with a control 2: none");
    (void)w16_DestroyWindow(c2);
    CHECK(pdos_fce_dialog() == dlg, "FCE: the control 2 gone: named");
    /* disabled; another window active */
    (void)w16_EnableWindow(dlg, 0);
    CHECK(pdos_fce_dialog() == 0u, "FCE: the dialog disabled: none");
    (void)w16_EnableWindow(dlg, 1);
    put_str(CLS_OFF, "FceWnd");
    top = w16_CreateWindow(BUF(CLS_OFF), BUF(TITLE_OFF), 0x80000000u | 0x10000000u | 0x00C00000u, 10, 10, 200, 100,
                           0u, 0u, HINST, 0u);
    pump();
    CHECK(top != 0u && w16_wnd_active() == top && pdos_fce_dialog() == 0u, "FCE: another window active: none");
    (void)w16_DestroyWindow(top);
    (void)w16_DestroyWindow(dlg);
    CHECK(pdos_fce_dialog() == 0u, "FCE: the dialog destroyed: none");
}

static void test_other_dialogs(void)
{
    static const uint16_t others[] = {129u, 133u, 135u, 136u, 138u, 139u, 141u, 142u, 143u,
                                      145u, 146u, 147u, 148u, 149u, 151u, 666u};
    HostEvent out[PI_MAX_OUT];
    HostEvent e;
    uint16_t dlg;
    uint16_t lb;
    uint16_t ed;
    int n;
    int k;
    fresh();
    /* DIALOG 130 as RunListBoxDialog shows it: OK 101, Exit 102, its LISTBOX 103 (style 0x40800003 | WS_VISIBLE) */
    dlg = open_dialog(130u);
    CHECK(dlg != 0u && pdos_fce_dialog() == 0u, "FCE: DIALOG 130 without a list (the Civilopedia entry page): none");
    lb = child(dlg, "LISTBOX", 103u, 0x00800003u);
    (void)w16_SetFocus(lb);
    CHECK(lb != 0u && pdos_fce_dialog() == dlg, "FCE: DIALOG 130 with its LISTBOX 103 (a Civilopedia list): named");
    (void)w16_DestroyWindow(dlg);
    /* DIALOG 140, the production list */
    dlg = open_dialog(140u);
    (void)w16_SetFocus(w16_GetDlgItem(dlg, 104));
    CHECK(dlg != 0u && pdos_fce_dialog() == dlg, "FCE: DIALOG 140 (OK, Cancel, HELP, LISTBOX 104, STATIC 106): named");
    (void)w16_DestroyWindow(dlg);
    /* DIALOG 137, the city name (OK 101, Go Back 102, EDIT 103, STATIC 104), its EDIT focused (10F0:00C6) */
    dlg = open_dialog(137u);
    ed = w16_GetDlgItem(dlg, 103);
    (void)w16_SetFocus(ed);
    CHECK(dlg != 0u && ed != 0u && pdos_fce_dialog() == dlg, "FCE: DIALOG 137 with its EDIT 103 focused: named");
    e = key(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_A);
    n = pdos_adapt_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && is_mark(&out[0], dlg), "FCE: DIALOG 137: Escape makes its character (n %d)", n);
    e = key(HOST_EV_KEYUP, 0x1Bu, 0x01u, PDOS_EVF_A);
    n = pdos_adapt_filter(&e, out, PI_MAX_OUT);
    CHECK(n == 1 && is_release(&out[0]), "FCE: DIALOG 137: the release is the core's (n %d)", n);
    (void)w16_ShowWindow(ed, 0);
    CHECK(pdos_fce_dialog() == 0u, "FCE: DIALOG 137 with its EDIT hidden: none");
    (void)w16_DestroyWindow(dlg);
    /* the other templates the game opens, and 133 and 138 (resources.md): none, with button 101 focused */
    for (k = 0; k < (int)(sizeof others / sizeof others[0]); k++) {
        uint16_t b;
        dlg = open_dialog(others[k]);
        b = w16_GetDlgItem(dlg, 101);
        if (b != 0u) {
            (void)w16_SetFocus(b);
        }
        CHECK(dlg != 0u && pdos_fce_dialog() == 0u, "FCE: DIALOG %u: none (window %04X)", (unsigned)others[k], dlg);
        (void)w16_DestroyWindow(dlg);
    }
    dlg = open_dialog(144u);
    CHECK(dlg != 0u && pdos_fce_dialog() == 0u, "FCE: DIALOG 144 (the setup pages): none");
    ed = child(dlg, "EDIT", 450u, 0x00810000u);  /* 1220:17E2: 0x50810000 */
    (void)w16_SetFocus(ed);
    CHECK(ed != 0u && pdos_fce_dialog() == 0u, "FCE: DIALOG 144 with an EDIT 450 (a setup name page): none");
    (void)w16_DestroyWindow(dlg);
}
#endif

int main(int argc, char **argv)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint16_t h;
    if (argc < 3) {
        printf("usage: test_pdos_fce <gamedata> <outdir>\n");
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
    if (disp_register_test(PROC_CODE, DC_WNDPROC, 10u, "fce_wndproc", (DispFnGeneric)fce_wndproc) != 0 ||
        disp_register_test(DLG_CODE, DC_DLGPROC, 10u, "fce_dlgproc", (DispFnGeneric)fce_dlgproc) != 0) {
        printf("FAIL: cannot register the test procedures\n");
        return 1;
    }
#if CIV_OBSERVER
    test_find_city();
    test_other_dialogs();
#else
    fresh();
    {
        HostEvent out[PI_MAX_OUT];
        uint16_t dlg = open_dialog(131u);
        int n;
        (void)w16_SetFocus(w16_GetDlgItem(dlg, 103));
        n = filt(HOST_EV_KEYDOWN, 0x1Bu, 0x01u, PDOS_EVF_A, out);
        CHECK(dlg != 0u && pdos_fce_dialog() == 0u && n == 1 && is_key(&out[0], HOST_EV_KEYDOWN, 0x1Bu) &&
                  !is_mark(&out[0], dlg),
              "FCE: without CIV_OBSERVER nothing is named: Escape on DIALOG 131 passes (n %d)", n);
        (void)w16_DestroyWindow(dlg);
    }
#endif
    disp_clear_test();
    vm_shutdown();
    free(data);
    return pdos_check_finish("test_pdos_fce");
}
