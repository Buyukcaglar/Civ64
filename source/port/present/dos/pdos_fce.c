/*
 * pdos_fce.c - extension FCE (docs/ext-FCE-record.md): Escape on the core's list, modal and name dialogs in the DOS
 * graphics (pdos_fce.h).  Portable C (prompt 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_fce.h"
#include "w16_obs.h"

#define FCE_CHILDREN 64                /* more children than any game dialog has: not one of these */

#if CIV_OBSERVER
/* the controls of one dialog that identify it (pdos_fce.h) */
typedef struct Ctls {
    uint8_t btn101, btn102, btn103;    /* BUTTONs with those ids */
    uint8_t lb103, lb104;              /* shown LISTBOXes with those ids */
    uint8_t edit103;                   /* a shown EDIT 103 */
    uint8_t static104, static106;      /* STATICs with those ids */
    uint8_t other_edit;                /* an EDIT with another id, or one not shown */
    uint8_t other_lb;                  /* a LISTBOX with another id, or one not shown */
    uint8_t id2;                       /* a control 2 (IDCANCEL) */
} Ctls;

/* the window's class is `name` (upper case; Win16 class names compare without case) */
static int cls_is(const W16qWnd *w, const char *name)
{
    size_t i;
    for (i = 0; name[i] != '\0'; i++) {
        char c = w->cls[i];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        if (c != name[i]) {
            return 0;
        }
    }
    return w->cls[i] == '\0';
}

/* 1 with c filled when the dialog's children could be read (at most FCE_CHILDREN), else 0 */
static int read_ctls(uint16_t dlg, Ctls *c)
{
    uint16_t h;
    int n = 0;
    memset(c, 0, sizeof *c);
    for (h = w16q_wnd_first(dlg); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (++n > FCE_CHILDREN || !w16q_wnd(h, &w)) {
            return 0;
        }
        if (w.id == 2u) {
            c->id2 = 1u;
        }
        if (cls_is(&w, "LISTBOX")) {
            if (w.shown && w.id == 103u) {
                c->lb103 = 1u;
            } else if (w.shown && w.id == 104u) {
                c->lb104 = 1u;
            } else {
                c->other_lb = 1u;
            }
        } else if (cls_is(&w, "BUTTON")) {
            c->btn101 = (uint8_t)(c->btn101 | (w.id == 101u));
            c->btn102 = (uint8_t)(c->btn102 | (w.id == 102u));
            c->btn103 = (uint8_t)(c->btn103 | (w.id == 103u));
        } else if (cls_is(&w, "EDIT")) {
            if (w.shown && w.id == 103u) {
                c->edit103 = 1u;
            } else {
                c->other_edit = 1u;
            }
        } else if (cls_is(&w, "STATIC")) {
            c->static104 = (uint8_t)(c->static104 | (w.id == 104u));
            c->static106 = (uint8_t)(c->static106 | (w.id == 106u));
        }
    }
    return 1;
}
#endif

uint16_t pdos_fce_dialog(void)
{
#if CIV_OBSERVER
    W16qWnd w;
    Ctls c;
    uint16_t d = w16q_active();
    int list;
    int prod;
    int name;
    if (d == 0u || !w16q_wnd(d, &w) || w.parent != w16q_desktop() || !w.shown || !w.enabled ||
        !read_ctls(d, &c) || c.id2 || c.other_lb || c.other_edit || !c.btn101 || !c.btn102) {
        return 0u;
    }
    list = c.lb103 && !c.lb104 && !c.btn103 && !c.edit103;                 /* 131 (with STATIC 106), or 130 with
                                                                              its list */
    prod = c.lb104 && !c.lb103 && c.btn103 && c.static106 && !c.edit103;   /* 140 */
    name = c.edit103 && c.static104 && !c.lb103 && !c.lb104 && !c.btn103;  /* 137 */
    return (list || prod || name) ? d : 0u;
#else
    return 0u;
#endif
}
