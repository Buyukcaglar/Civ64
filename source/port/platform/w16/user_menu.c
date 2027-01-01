/*
 * user_menu.c - menus of the Win16 emulation (prompt 5.5; portable C): the class menu of a
 * top-level window loaded from the module's MENU resource (w16_menu_attach, called by
 * CreateWindow), EnableMenuItem, CheckMenuItem, ModifyMenu and DrawMenuBar, and the menu
 * lookups that TranslateAccelerator (user_misc.c) makes.  GetMenu is in user_wnd.c.
 *
 * Scope (recorded): the menu state that the game reads and writes (UpdateGameMenus 1048:0000,
 * BuildShowHideMenuLabel 1048:0101 and their callers), the accelerators' menu checks, and the
 * item lookups of the menu bar's drawing (user_wnd.c, P4-2) and of menu tracking (mouse and
 * Alt/F10 keyboard menus, WM_INITMENU, WM_INITMENUPOPUP, WM_MENUSELECT, WM_COMMAND from a chosen
 * item: user_menutrack.c, P4-3).  The game handles none of WM_INITMENU, WM_INITMENUPOPUP or
 * WM_MENUSELECT (no such case in claude/src/c).
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK's description, not verified
 * here):
 *  - The MENU resource is the Win16 template: MENUITEMTEMPLATEHEADER (versionNumber 0, offset 0),
 *    then items: WORD flags; for an item without MF_POPUP (0x10) a WORD command id; the
 *    NUL-terminated text.  An MF_POPUP item is followed by its popup's items; MF_END (0x80)
 *    marks the last item of a level and is not kept in the item's flags.  Each popup is a menu
 *    of its own with a USER handle (HWND and HMENU share the USER pool, DESIGN.md 3.6).
 *  - Item lookup: MF_BYPOSITION (0x400) takes the position in the given menu; otherwise the
 *    first item with the command id in a depth-first walk of the menu and its popups (a popup
 *    item itself is not found by command).
 *  - EnableMenuItem: the item's MF_GRAYED (1) and MF_DISABLED (2) bits become uEnable & 3; the
 *    result is the previous bits, -1 when there is no such item.
 *  - CheckMenuItem: MF_CHECKED (8) set when uCheck has it, else cleared; the result is the
 *    previous MF_CHECKED bit (8 or 0), -1 when there is no such item.
 *  - ModifyMenu: the item becomes fuFlags without MF_BYPOSITION; MF_POPUP takes idNewItem as the
 *    popup's handle, otherwise idNewItem is the command id; MF_SEPARATOR (0x800) has no text,
 *    MF_BITMAP (4) and MF_OWNERDRAW (0x100) are not supported (the game uses neither: a
 *    fault); otherwise the text at lpNewItem is copied.  The result is TRUE, FALSE when there is
 *    no such item.
 *  - DrawMenuBar repaints the window's frame and menu bar at once (no message; choice).
 *  - Destroying a window destroys its menu and the menu's popups.
 *  - The system menu (P4-5; items and states in user_menutrack.c's rules): one popup menu with a
 *    USER handle allocated at its first use and rebuilt for each window that opens it (choice:
 *    Windows 3.1 keeps a system menu per window; the program never calls GetSystemMenu).
 */
#include <string.h>

#include "host.h"
#include "ne.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"

#define MF_GRAYED 0x0001u
#define MF_DISABLED 0x0002u
#define MF_BITMAP 0x0004u
#define MF_CHECKED 0x0008u
#define MF_POPUP 0x0010u
#define MF_END 0x0080u
#define MF_OWNERDRAW 0x0100u
#define MF_BYPOSITION 0x0400u
#define MF_SEPARATOR 0x0800u

#define RT_MENU 4u
#define MAX_MENUS 64
#define MAX_ITEMS 48
#define MAX_TEXT 64

typedef struct MenuItem {
    uint16_t flags;            /* MF_* without MF_END */
    uint16_t id;               /* command id, or the popup's handle */
    char text[MAX_TEXT];
} MenuItem;

typedef struct Menu {
    uint16_t handle;           /* 0: free slot */
    int n;
    MenuItem item[MAX_ITEMS];
} Menu;

static Menu g_menus[MAX_MENUS];
static uint16_t g_sysmenu;     /* the system menu (P4-5), 0 until its first use */
static uint32_t g_gen;         /* OPT-DISPLAY-NATIVE-MENU: changes at every change of a menu (host.h) */

static Menu *M(uint16_t h)
{
    int i;
    if (h == 0u) {
        return NULL;
    }
    for (i = 0; i < MAX_MENUS; i++) {
        if (g_menus[i].handle == h) {
            return &g_menus[i];
        }
    }
    return NULL;
}

static Menu *menu_new(void)
{
    int i;
    for (i = 0; i < MAX_MENUS; i++) {
        if (g_menus[i].handle == 0u) {
            uint16_t h = w16_user_handle_new();
            if (h == 0u) {
                return NULL;
            }
            memset(&g_menus[i], 0, sizeof g_menus[i]);
            g_menus[i].handle = h;
            g_gen++;
            return &g_menus[i];
        }
    }
    vm_fault(VM_FAULT_INTERNAL, 0u, "menus: more than 64 menus");
    return NULL;
}

static void menu_destroy(uint16_t h)
{
    Menu *m = M(h);
    int i;
    if (m == NULL) {
        return;
    }
    m->handle = 0u;                       /* first, so a popup that names it cannot loop */
    g_gen++;
    for (i = 0; i < m->n; i++) {
        if (m->item[i].flags & MF_POPUP) {
            menu_destroy(m->item[i].id);
        }
    }
    w16_user_handle_free(h);
}

void w16_menu_reset(void)
{
    memset(g_menus, 0, sizeof g_menus); /* the USER pool is reinitialised by w16_user_reset */
    g_sysmenu = 0u;
    g_gen++;
}

uint32_t w16_menu_generation(void)
{
    return g_gen;
}

int w16_native_menu_item(uint16_t hmenu, int pos, uint16_t *flags, uint16_t *id, char *text, int max)
{
    const Menu *m = M(hmenu);
    if (m == NULL || pos < 0 || pos >= m->n) {
        return 0;
    }
    *flags = m->item[pos].flags;
    *id = m->item[pos].id;
    if (text != NULL && max > 0) {
        size_t n = strlen(m->item[pos].text);
        n = n < (size_t)(max - 1) ? n : (size_t)(max - 1);
        memcpy(text, m->item[pos].text, n);
        text[n] = '\0';
    }
    return 1;
}

uint16_t w16_menu_system(uint32_t style, int dlgframe)
{
    static const struct { const char *text; uint16_t id; } items[] = {
        { "&Restore", 0xF120u }, { "&Move", 0xF010u }, { "&Size", 0xF000u }, { "Mi&nimize", 0xF020u },
        { "Ma&ximize", 0xF030u }, { "", 0u }, { "&Close\tAlt+F4", 0xF060u }, { "", 0u },
        { "S&witch To...\tCtrl+Esc", 0xF130u }
    };
    int st = (style & 0x20000000u) ? 1 : (style & 0x01000000u) ? 2 : 0;   /* WS_MINIMIZE, WS_MAXIMIZE */
    int dialog = dlgframe && !(style & 0x00070000u);   /* no WS_THICKFRAME or boxes */
    Menu *m = M(g_sysmenu);
    size_t k;
    if (m == NULL) {
        m = menu_new();
        if (m == NULL) {
            return 0u;
        }
        g_sysmenu = m->handle;
    }
    m->n = 0;
    for (k = 0; k < sizeof items / sizeof items[0]; k++) {
        MenuItem *it = &m->item[m->n];
        uint16_t id = items[k].id;
        int on = 1;
        if (dialog && id != 0xF010u && id != 0xF060u) {
            continue;
        }
        switch (id) {
        case 0xF120u: on = st != 0; break;                                      /* Restore */
        case 0xF010u: on = st != 2; break;                                      /* Move */
        case 0xF000u: on = (style & 0x00040000u) != 0u && st == 0; break;       /* Size */
        case 0xF020u: on = (style & 0x00020000u) != 0u && st != 1; break;       /* Minimize */
        case 0xF030u: on = (style & 0x00010000u) != 0u && st != 2; break;       /* Maximize */
        default: break;
        }
        it->flags = (uint16_t)(id == 0u ? MF_SEPARATOR : on ? 0u : MF_GRAYED);
        it->id = id;
        strncpy(it->text, items[k].text, MAX_TEXT - 1);
        it->text[MAX_TEXT - 1] = '\0';
        m->n++;
    }
    return g_sysmenu;
}

void w16_menu_window_gone(uint16_t hmenu)
{
    menu_destroy(hmenu);
}

/* one level of a menu template at p[*off..end); returns the menu's handle (0 on a bad template) */
static uint16_t parse_level(const uint8_t *p, uint32_t end, uint32_t *off, int depth)
{
    Menu *m;
    uint16_t h;
    if (depth > 8) {
        return 0u;
    }
    m = menu_new();
    if (m == NULL) {
        return 0u;
    }
    h = m->handle;
    for (;;) {
        uint16_t flags;
        MenuItem *it;
        uint32_t k;
        if (*off + 2u > end || m->n >= MAX_ITEMS) {
            return 0u;
        }
        flags = (uint16_t)(p[*off] | (p[*off + 1u] << 8));
        *off += 2u;
        it = &m->item[m->n];
        it->flags = (uint16_t)(flags & ~MF_END);
        if (!(flags & MF_POPUP)) {
            if (*off + 2u > end) {
                return 0u;
            }
            it->id = (uint16_t)(p[*off] | (p[*off + 1u] << 8));
            *off += 2u;
        }
        for (k = 0; *off < end && p[*off] != 0u; (*off)++) {
            if (k + 1u < MAX_TEXT) {
                it->text[k++] = (char)p[*off];
            }
        }
        it->text[k] = '\0';
        if (*off >= end) {
            return 0u;
        }
        (*off)++;                             /* the NUL */
        if (it->text[0] == '\0' && !(flags & MF_POPUP) && it->id == 0u) {
            it->flags = (uint16_t)(it->flags | MF_SEPARATOR);   /* MENUITEM SEPARATOR */
        }
        m->n++;
        if (flags & MF_POPUP) {
            uint16_t sub = parse_level(p, end, off, depth + 1);
            if (sub == 0u) {
                return 0u;
            }
            m = M(h);                         /* (no reallocation: fixed slots) */
            m->item[m->n - 1].id = sub;
        }
        if (flags & MF_END) {
            return h;
        }
    }
}

void w16_menu_attach(uint16_t hwnd, vptr_t menu_name, uint16_t *hmenu)
{
    const NeFile *ne = ne_loaded();
    const NeResource *r;
    uint16_t id;
    uint32_t off = 4u;                        /* after MENUITEMTEMPLATEHEADER */
    (void)hwnd;
    *hmenu = 0u;
    if (VM_SEL(menu_name) != 0u) {
        vm_fault(VM_FAULT_INTERNAL, menu_name, "menus: a menu named by a string");
        return;
    }
    id = VM_OFF(menu_name);
    r = ne == NULL ? NULL : ne_find_resource(ne, RT_MENU, id);
    if (r == NULL || r->length < 6u || r->offset + r->length > ne->size) {
        vm_fault(VM_FAULT_INTERNAL, menu_name, "menus: no MENU resource of that id");
        return;
    }
    *hmenu = parse_level(ne->data + r->offset, r->length, &off, 0);
    if (*hmenu == 0u) {
        vm_fault(VM_FAULT_INTERNAL, menu_name, "menus: the MENU resource cannot be read");
    }
}

/* the item of hmenu (or of its popups) named by `item` and the MF_BYPOSITION bit of flags */
static MenuItem *find_item(uint16_t hmenu, uint16_t item, uint16_t flags, int depth)
{
    Menu *m = M(hmenu);
    int i;
    if (m == NULL || depth > 8) {
        return NULL;
    }
    if (flags & MF_BYPOSITION) {
        return item < (uint16_t)m->n ? &m->item[item] : NULL;
    }
    for (i = 0; i < m->n; i++) {
        if (m->item[i].flags & MF_POPUP) {
            MenuItem *s = find_item(m->item[i].id, item, flags, depth + 1);
            if (s != NULL) {
                return s;
            }
        } else if (m->item[i].id == item && !(m->item[i].flags & MF_SEPARATOR)) {
            return &m->item[i];
        }
    }
    return NULL;
}

int w16_menu_command_state(uint16_t hmenu, uint16_t id)
{
    MenuItem *it = find_item(hmenu, id, 0u, 0);
    return it == NULL ? -1 : (int)(it->flags & (MF_GRAYED | MF_DISABLED));
}

int16_t w16_EnableMenuItem(uint16_t hmenu, uint16_t idEnableItem, uint16_t uEnable)
{
    MenuItem *it = find_item(hmenu, idEnableItem, uEnable, 0);
    uint16_t old;
    if (it == NULL) {
        return -1;
    }
    old = (uint16_t)(it->flags & (MF_GRAYED | MF_DISABLED));
    it->flags = (uint16_t)((it->flags & ~(MF_GRAYED | MF_DISABLED)) |
                           (uEnable & (MF_GRAYED | MF_DISABLED)));
    if ((it->flags & (MF_GRAYED | MF_DISABLED)) != old) {
        g_gen++;
    }
    return (int16_t)old;
}

int16_t w16_CheckMenuItem(uint16_t hmenu, uint16_t idCheckItem, uint16_t uCheck)
{
    MenuItem *it = find_item(hmenu, idCheckItem, uCheck, 0);
    uint16_t old;
    if (it == NULL) {
        return -1;
    }
    old = (uint16_t)(it->flags & MF_CHECKED);
    it->flags = (uint16_t)((it->flags & ~MF_CHECKED) | (uCheck & MF_CHECKED));
    if ((it->flags & MF_CHECKED) != old) {
        g_gen++;
    }
    return (int16_t)old;
}

int16_t w16_ModifyMenu(uint16_t hmenu, uint16_t idItem, uint16_t fuFlags, uint16_t idNewItem,
                       vptr_t lpNewItem)
{
    MenuItem *it = find_item(hmenu, idItem, fuFlags, 0);
    uint32_t k;
    if (it == NULL) {
        return 0;
    }
    if (fuFlags & (MF_BITMAP | MF_OWNERDRAW)) {
        vm_fault(VM_FAULT_INTERNAL, fuFlags, "ModifyMenu: bitmap and owner-drawn items are not "
                 "supported");
        return 0;
    }
    it->flags = (uint16_t)(fuFlags & ~(MF_BYPOSITION | MF_END));
    it->id = idNewItem;
    it->text[0] = '\0';
    if (!(fuFlags & MF_SEPARATOR) && lpNewItem != 0u) {
        for (k = 0; k + 1u < MAX_TEXT; k++) {
            it->text[k] = (char)mem_rd8(fp_add(lpNewItem, k));
            if (it->text[k] == '\0') {
                break;
            }
        }
        it->text[MAX_TEXT - 1] = '\0';
    }
    g_gen++;
    return 1;
}

void w16_DrawMenuBar(uint16_t hwnd)
{
    w16_wnd_nc_redraw(hwnd);
}

int w16_menu_command_popup(uint16_t hmenu, uint16_t id, uint16_t *popup, int *pos)
{
    Menu *m = M(hmenu);
    int i;
    if (m == NULL) {
        return 0;
    }
    for (i = 0; i < m->n; i++) {
        if (m->item[i].flags & MF_POPUP) {
            if (find_item(m->item[i].id, id, 0u, 1) != NULL) {
                *popup = m->item[i].id;
                *pos = i;
                return 1;
            }
        } else if (m->item[i].id == id && !(m->item[i].flags & MF_SEPARATOR)) {
            *popup = 0u;
            *pos = i;
            return 1;
        }
    }
    return 0;
}

int w16_menu_count(uint16_t hmenu)
{
    Menu *m = M(hmenu);
    return m != NULL ? m->n : -1;
}

int32_t w16_menu_item_id(uint16_t hmenu, uint16_t pos)
{
    Menu *m = M(hmenu);
    if (m == NULL || pos >= (uint16_t)m->n) {
        return -1;
    }
    return (int32_t)m->item[pos].id;
}

const char *w16_menu_item_text(uint16_t hmenu, uint16_t item, uint16_t flags)
{
    MenuItem *it = find_item(hmenu, item, flags, 0);
    return it != NULL ? it->text : NULL;
}

int w16_menu_item_flags(uint16_t hmenu, uint16_t item, uint16_t flags)
{
    MenuItem *it = find_item(hmenu, item, flags, 0);
    return it != NULL ? (int)it->flags : -1;
}
