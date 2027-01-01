/*
 * user_misc.c - smaller USER services of the Win16 emulation (portable C; prompt 5.5):
 * GetSystemMetrics, LoadIcon, LoadAccelerators/TranslateAccelerator, sndPlaySound (MMSYSTEM)
 * and the class-menu hook (MessageBox: user_msgbox.c).
 *
 * Recorded rules:
 *  - GetSystemMetrics returns the Windows 3.1 VGA values of the table below (platform fact
 *    (inferred) from general knowledge of the VGA driver's metrics, not verified here; FIDELITY
 *    F31); indexes outside the table return 0.
 *  - LoadIcon: IDI_* system icons (hinst 0, 32512..32516) and module GROUP_ICON resources load
 *    like cursors (user_cursor.c): a global block holding the first 32x32 16-colour image
 *    (else the first image) of the group, cached per (instance, id).  The icon is drawn by the
 *    host window and, for a minimized window, by the window manager (P4-5, w16_icon_decode: a DIB
 *    of 1, 4 or 8 bits per pixel with its AND mask; at most 32 x 32 pixels are read).
 *  - LoadAccelerators copies the module's ACCELERATOR resource into a global block and returns
 *    its handle; the table is parsed when loaded.  TranslateAccelerator matches WM_KEYDOWN/
 *    WM_SYSKEYDOWN against FVIRTKEY entries with exactly the Shift/Ctrl/Alt states of the entry
 *    (emulated key states of VK_SHIFT, VK_CONTROL, VK_MENU), and WM_CHAR/WM_SYSCHAR against
 *    ASCII entries (WM_SYSCHAR for FALT entries).  A match sends WM_COMMAND(id, MAKELONG(0, 1))
 *    to the window and returns 1 (platform fact (inferred): Windows 3.1 SDK).  Q5 (decided,
 *    platform fact (inferred) from the SDK's description of TranslateAccelerator): when the
 *    command is an item of the window's menu that is grayed or disabled, or the window is
 *    disabled, the key is taken (1) without any message; otherwise, for an item of the menu and
 *    without a capture, WM_INITMENU(menu) and WM_INITMENUPOPUP(the bar's popup that holds the item,
 *    MAKELONG(its position, 0); choice for an item of a cascade: its bar popup only) come first, as
 *    if the menu were opened, then WM_COMMAND.  A command that is no item of the menu sends
 *    WM_COMMAND alone.  A minimized window's accelerators work as a normal window's (choice; the
 *    Windows 3.1 SDK's rule for minimized windows is not modelled: the minimized map window still
 *    receives its commands; FIDELITY F76 lists the rule as not modelled).
 *  - sndPlaySound: the game plays only asynchronously (1150:00BE, SND_ASYNC) and stops with a
 *    NULL name (1150:012D).  The name resolves through the virtual DOS like a file; the back end
 *    plays the file of the run's data directory.  Returns 1 when the file exists, else 1 unless
 *    SND_NODEFAULT (choice: the default sound counts as played).
 *  - MessageBox: user_msgbox.c (P4-6).
 */
#include <string.h>

#include "dos.h"
#include "host.h"
#include "ne.h"
#include "queue.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

/* ---- system metrics ------------------------------------------------------------------------------ */

static const int16_t g_metrics[] = {
    640,    /*  0 SM_CXSCREEN */
    480,    /*  1 SM_CYSCREEN */
    17,     /*  2 SM_CXVSCROLL */
    17,     /*  3 SM_CYHSCROLL */
    20,     /*  4 SM_CYCAPTION */
    1,      /*  5 SM_CXBORDER */
    1,      /*  6 SM_CYBORDER */
    4,      /*  7 SM_CXDLGFRAME */
    4,      /*  8 SM_CYDLGFRAME */
    17,     /*  9 SM_CYVTHUMB */
    17,     /* 10 SM_CXHTHUMB */
    32,     /* 11 SM_CXICON */
    32,     /* 12 SM_CYICON */
    32,     /* 13 SM_CXCURSOR */
    32,     /* 14 SM_CYCURSOR */
    18,     /* 15 SM_CYMENU */
    640,    /* 16 SM_CXFULLSCREEN */
    460,    /* 17 SM_CYFULLSCREEN: SM_CYSCREEN - SM_CYCAPTION */
    0,      /* 18 SM_CYKANJIWINDOW */
    1,      /* 19 SM_MOUSEPRESENT */
    17,     /* 20 SM_CYVSCROLL */
    17,     /* 21 SM_CXHSCROLL */
    0,      /* 22 SM_DEBUG */
    0,      /* 23 SM_SWAPBUTTON */
    0, 0, 0, 0,     /* 24..27 SM_RESERVED1..4 */
    100,    /* 28 SM_CXMIN */
    28,     /* 29 SM_CYMIN */
    18,     /* 30 SM_CXSIZE */
    18,     /* 31 SM_CYSIZE */
    3,      /* 32 SM_CXFRAME */
    3,      /* 33 SM_CYFRAME */
    100,    /* 34 SM_CXMINTRACK */
    28,     /* 35 SM_CYMINTRACK */
    4,      /* 36 SM_CXDOUBLECLK */
    4,      /* 37 SM_CYDOUBLECLK */
    64,     /* 38 SM_CXICONSPACING */
    64,     /* 39 SM_CYICONSPACING */
    0,      /* 40 SM_MENUDROPALIGNMENT */
    0,      /* 41 SM_PENWINDOWS */
    0,      /* 42 SM_DBCSENABLED */
};

int16_t w16_GetSystemMetrics(int16_t nIndex)
{
    if (nIndex < 0 || (size_t)nIndex >= sizeof g_metrics / sizeof g_metrics[0]) {
        return 0;
    }
    switch (nIndex) {                         /* the screen's size (the table: 640x480; F105) */
    case 0:                                   /* SM_CXSCREEN */
    case 16:                                  /* SM_CXFULLSCREEN */
        return (int16_t)W16_SCREEN_W;
    case 1:                                   /* SM_CYSCREEN */
        return (int16_t)W16_SCREEN_H;
    case 17:                                  /* SM_CYFULLSCREEN: SM_CYSCREEN - SM_CYCAPTION */
        return (int16_t)(W16_SCREEN_H - g_metrics[4]);
    default:
        break;
    }
    return g_metrics[nIndex];
}

/* ---- resources in global blocks ---------------------------------------------------------------- */

#define RT_ICON 3u
#define RT_ACCELERATOR 9u
#define RT_GROUP_ICON 14u

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint16_t new_block(const uint8_t *data, uint32_t n)
{
    uint16_t h = 0;
    uint16_t sel = vm_block_alloc(n, 0x0042u /* GHND */, &h);
    if (sel == 0u) {
        return 0;
    }
    mem_write_bytes(VM_PTR(sel, 0u), data, n);
    return h;
}

/* the module resource named by a far pointer: integer id or "#nnn" (the program uses ids) */
static int res_id(vptr_t name, uint16_t *id)
{
    char s[8];
    uint32_t i;
    uint32_t v = 0;
    if (VM_SEL(name) == 0u) {
        *id = VM_OFF(name);
        return 0;
    }
    for (i = 0; i + 1u < sizeof s; i++) {
        s[i] = (char)mem_rd8(fp_add(name, i));
        if (s[i] == '\0') {
            break;
        }
    }
    s[sizeof s - 1u] = '\0';
    if (s[0] != '#') {
        return -1;
    }
    for (i = 1; s[i] >= '0' && s[i] <= '9'; i++) {
        v = v * 10u + (uint32_t)(s[i] - '0');
    }
    *id = (uint16_t)v;
    return 0;
}

#define MAX_ICONS 8
static struct { uint16_t hinst, id, handle; uint32_t size; } g_icons[MAX_ICONS];
static int g_nicons;

static uint16_t load_module_icon(uint16_t id, uint32_t *size)
{
    const NeFile *ne = ne_loaded();
    const NeResource *grp;
    const NeResource *ico;
    const uint8_t *g;
    uint16_t count;
    uint16_t pick;
    uint16_t i;
    if (ne == NULL) {
        return 0;
    }
    grp = ne_find_resource(ne, RT_GROUP_ICON, id);
    if (grp == NULL || grp->length < 6u + 14u || grp->offset + grp->length > ne->size) {
        return 0;
    }
    g = ne->data + grp->offset;
    count = rd16(g + 4u);
    if (count == 0u || 6u + 14u * (uint32_t)count > grp->length) {
        return 0;
    }
    /* RESDIR: width, height, colour count, reserved (1 each), planes, bit count (2 each),
     * bytes (4), id (2) */
    pick = rd16(g + 6u + 12u);
    for (i = 0; i < count; i++) {
        const uint8_t *e = g + 6u + 14u * i;
        if (e[0] == 32u && e[1] == 32u && e[2] == 16u) {
            pick = rd16(e + 12u);
            break;
        }
    }
    ico = ne_find_resource(ne, RT_ICON, pick);
    if (ico == NULL || ico->length == 0u || ico->offset + ico->length > ne->size) {
        return 0;
    }
    *size = ico->length;
    return new_block(ne->data + ico->offset, ico->length);
}

uint16_t w16_LoadIcon(uint16_t hinst, vptr_t lpszIcon)
{
    uint16_t id;
    uint16_t h;
    uint32_t size = 2u;
    int i;
    if (res_id(lpszIcon, &id) != 0) {
        return 0;
    }
    for (i = 0; i < g_nicons; i++) {
        if (g_icons[i].hinst == hinst && g_icons[i].id == id) {
            return g_icons[i].handle;
        }
    }
    if (hinst == 0u) {
        uint8_t idi[2];
        if (id < 32512u || id > 32516u) {
            return 0;
        }
        idi[0] = (uint8_t)(id & 0xFFu);
        idi[1] = (uint8_t)(id >> 8);
        h = new_block(idi, 2u);
    } else {
        h = load_module_icon(id, &size);
    }
    if (h != 0u && g_nicons < MAX_ICONS) {
        g_icons[g_nicons].hinst = hinst;
        g_icons[g_nicons].id = id;
        g_icons[g_nicons].handle = h;
        g_icons[g_nicons].size = size;
        g_nicons++;
    }
    return h;
}

int w16_icon_decode(uint16_t hicon, uint32_t *rgb, uint8_t *mask, int *width, int *height)
{
    uint8_t *b;
    uint32_t size = 0u;
    uint32_t hdr;
    uint32_t ncol;
    uint32_t xs = 0u;
    uint32_t as = 0u;
    uint32_t pal = 0u;
    uint32_t xo = 0u;
    uint32_t ao = 0u;
    int32_t w;
    int32_t h;
    uint16_t bits;
    int i;
    int x;
    int y;
    int ok = 0;
    for (i = 0; i < g_nicons; i++) {
        if (g_icons[i].handle == hicon && hicon != 0u) {
            size = g_icons[i].size;
        }
    }
    if (size < 40u) {
        return 0;                             /* a system icon (IDI_*) or none */
    }
    b = (uint8_t *)host_alloc(size);
    mem_read_bytes(VM_PTR(vm_handle_to_sel(hicon), 0u), b, size);
    hdr = rd16(b) | ((uint32_t)rd16(b + 2u) << 16);
    w = (int32_t)(rd16(b + 4u) | ((uint32_t)rd16(b + 6u) << 16));
    h = (int32_t)(rd16(b + 8u) | ((uint32_t)rd16(b + 10u) << 16)) / 2;
    bits = rd16(b + 14u);
    ncol = rd16(b + 32u) | ((uint32_t)rd16(b + 34u) << 16);
    if (hdr >= 40u && hdr < size && w > 0 && w <= 256 && h > 0 && h <= 256 &&
        (bits == 1u || bits == 4u || bits == 8u)) {
        if (ncol == 0u || ncol > (1u << bits)) {
            ncol = 1u << bits;
        }
        xs = (((uint32_t)w * bits + 31u) / 32u) * 4u;
        as = (((uint32_t)w + 31u) / 32u) * 4u;
        pal = hdr;
        xo = pal + 4u * ncol;
        ao = xo + xs * (uint32_t)h;
        ok = ao + as * (uint32_t)h <= size;
    }
    if (ok) {
        *width = w > 32 ? 32 : (int)w;
        *height = h > 32 ? 32 : (int)h;
        for (y = 0; y < *height; y++) {
            uint32_t row = (uint32_t)(h - 1 - y);           /* bottom-up rows */
            for (x = 0; x < *width; x++) {
                uint32_t bit = (uint32_t)x * bits;
                uint32_t v = b[xo + row * xs + bit / 8u];
                const uint8_t *q;
                v = (v >> (8u - bits - bit % 8u)) & ((1u << bits) - 1u);
                q = b + pal + 4u * (v < ncol ? v : 0u);
                rgb[y * 32 + x] = (uint32_t)q[2] | ((uint32_t)q[1] << 8) | ((uint32_t)q[0] << 16);
                mask[y * 32 + x] = (uint8_t)((b[ao + row * as + (uint32_t)x / 8u] >> (7u - (uint32_t)x % 8u)) & 1u);
            }
        }
    }
    host_free(b);
    return ok;
}

/* ---- accelerators ------------------------------------------------------------------------------- */

#define FVIRTKEY 0x01u
#define FSHIFT 0x04u
#define FCONTROL 0x08u
#define FALT 0x10u
#define ACC_LAST 0x80u
#define MAX_ACCTABLES 4
#define MAX_ACC 64

typedef struct AccTable {
    uint16_t handle;
    int n;
    struct { uint8_t flags; uint16_t key, id; } e[MAX_ACC];
} AccTable;

static AccTable g_acc[MAX_ACCTABLES];
static int g_nacc;

void w16_user_misc_reset(void)
{
    memset(g_icons, 0, sizeof g_icons);
    g_nicons = 0;
    memset(g_acc, 0, sizeof g_acc);
    g_nacc = 0;
}

uint16_t w16_LoadAccelerators(uint16_t hinst, vptr_t lpszTableName)
{
    const NeFile *ne = ne_loaded();
    const NeResource *r;
    const uint8_t *p;
    uint16_t id;
    uint16_t h;
    AccTable *t;
    uint32_t off;
    (void)hinst;
    if (ne == NULL || res_id(lpszTableName, &id) != 0) {
        return 0;
    }
    r = ne_find_resource(ne, RT_ACCELERATOR, id);
    if (r == NULL || r->length < 5u || r->offset + r->length > ne->size || g_nacc == MAX_ACCTABLES) {
        return 0;
    }
    h = new_block(ne->data + r->offset, r->length);
    if (h == 0u) {
        return 0;
    }
    t = &g_acc[g_nacc++];
    memset(t, 0, sizeof *t);
    t->handle = h;
    p = ne->data + r->offset;
    for (off = 0; off + 5u <= r->length && t->n < MAX_ACC; off += 5u) {
        t->e[t->n].flags = p[off];
        t->e[t->n].key = rd16(p + off + 1u);
        t->e[t->n].id = rd16(p + off + 3u);
        t->n++;
        if (p[off] & ACC_LAST) {
            break;
        }
    }
    return h;
}

int16_t w16_TranslateAccelerator(uint16_t hwnd, uint16_t haccl, vptr_t lpmsg)
{
    uint16_t message = mem_rd16(fp_add(lpmsg, 2u));
    uint16_t wParam = mem_rd16(fp_add(lpmsg, 4u));
    AccTable *t = NULL;
    int shift;
    int ctrl;
    int alt;
    int i;
    for (i = 0; i < g_nacc; i++) {
        if (g_acc[i].handle == haccl) {
            t = &g_acc[i];
        }
    }
    if (t == NULL || !w16_wnd_is_window(hwnd)) {
        return 0;
    }
    if (message != 0x0100u && message != 0x0104u && message != 0x0102u && message != 0x0106u) {
        return 0;
    }
    shift = (w16_queue_key(0x10u) & 0x80u) != 0u;
    ctrl = (w16_queue_key(0x11u) & 0x80u) != 0u;
    alt = (w16_queue_key(0x12u) & 0x80u) != 0u;
    for (i = 0; i < t->n; i++) {
        uint8_t f = t->e[i].flags;
        int hit;
        if (f & FVIRTKEY) {
            hit = (message == 0x0100u || message == 0x0104u) && t->e[i].key == wParam &&
                  ((f & FSHIFT) != 0u) == shift && ((f & FCONTROL) != 0u) == ctrl &&
                  ((f & FALT) != 0u) == alt;
        } else {
            hit = t->e[i].key == wParam &&
                  (((f & FALT) != 0u) ? message == 0x0106u : message == 0x0102u);
        }
        if (hit) {
            /* Q5 (rule above): a grayed or disabled item, or a disabled window: taken, no message */
            uint16_t hmenu = w16_GetMenu(hwnd);
            int state = w16_menu_command_state(hmenu, t->e[i].id);
            uint16_t popup;
            int pos;
            if (state > 0 || !w16_IsWindowEnabled(hwnd)) {
                return 1;
            }
            if (state == 0 && w16_wnd_capture() == 0u) {
                (void)w16_send(hwnd, 0x0116u /* WM_INITMENU */, hmenu, 0u);
                if (w16_wnd_is_window(hwnd) &&
                    w16_menu_command_popup(w16_GetMenu(hwnd), t->e[i].id, &popup, &pos) && popup != 0u) {
                    (void)w16_send(hwnd, 0x0117u /* WM_INITMENUPOPUP */, popup, (uint32_t)(uint16_t)pos);
                }
                if (!w16_wnd_is_window(hwnd)) {
                    return 1;
                }
            }
            W16_TRACE("accel", t->e[i].id, hwnd, NULL);
            (void)w16_send(hwnd, 0x0111u /* WM_COMMAND */, t->e[i].id, 0x00010000u);
            return 1;
        }
    }
    return 0;
}

/* ---- sound ------------------------------------------------------------------------------------- */

int16_t w16_sndPlaySound(vptr_t lpszSoundName, uint16_t wFlags)
{
    char name[16];
    W16_OBS_SOUND(OBS_SOUND, lpszSoundName, wFlags);
    if (lpszSoundName == 0u) {
        host_play_sound(NULL, 0);
        return 1;
    }
    if (dos_canonical(lpszSoundName, name, sizeof name) != 0 || !host_file_exists(name)) {
        return (int16_t)((wFlags & 0x0002u) == 0u);
    }
    host_play_sound(name, (wFlags & 0x0001u) != 0u);
    return 1;
}

/* MessageBeep: the system's default sound for every uAlert (platform fact (inferred): the game
 * passes only -1, at 10F0:01F2 for an empty name, and Windows 3.1 has no sound of its own for
 * -1) */
void w16_MessageBeep(uint16_t uAlert)
{
    (void)uAlert;
    W16_OBS_SOUND(OBS_BEEP, 0u, uAlert);
    host_beep();
}

/* ---- help ---------------------------------------------------------------------------------- */

/* WinHelp: the port has no Windows help viewer (Windows 10 and 11 have none for .hlp files).  The
 * call is recorded in the host log and returns TRUE, as when WINHELP.EXE took the command.  Any
 * command but HELP_QUIT (2) then shows a message box (MB_OK | MB_ICONASTERISK, owned by hwnd) that
 * explains this; HELP_QUIT at exit is silent (prompt 5.5 "Help"; FIDELITY F84).  No other
 * program is started.  Both callers discard the result: 1008:0373 (HELP_QUIT on exit) and
 * 1048:0539 (HELP_CONTENTS from the Help menu). */
int16_t w16_WinHelp(uint16_t hwnd, vptr_t lpszHelpFile, uint16_t fuCommand, uint32_t dwData)
{
    char msg[96];
    char file[40];
    uint32_t i;
    for (i = 0; lpszHelpFile != 0u && i + 1u < sizeof file; i++) {
        file[i] = (char)mem_rd8(fp_add(lpszHelpFile, i));
        if (file[i] == '\0') {
            break;
        }
    }
    file[i] = '\0';
    (void)dwData;
    strcpy(msg, "WinHelp \"");
    strcat(msg, file);
    strcat(msg, "\" command ");
    {
        size_t at = strlen(msg);
        msg[at++] = (char)('0' + (fuCommand / 10000u) % 10u);
        msg[at++] = (char)('0' + (fuCommand / 1000u) % 10u);
        msg[at++] = (char)('0' + (fuCommand / 100u) % 10u);
        msg[at++] = (char)('0' + (fuCommand / 10u) % 10u);
        msg[at++] = (char)('0' + fuCommand % 10u);
        msg[at] = '\0';
    }
    strcat(msg, " (no help viewer)");
    host_log(msg);
    if (fuCommand != 0x0002u) {
        static const char text[] =
            "Help is not available: Windows 10 and 11 have no viewer for Windows 3.1 help files, "
            "so CIVHELP.HLP cannot be shown.";
        static const char title[] = "Civilization Help";
        uint32_t mark = w16_scratch_mark();
        vptr_t t = w16_scratch_alloc((uint32_t)sizeof text);
        vptr_t c = w16_scratch_alloc((uint32_t)sizeof title);
        if (t != 0u && c != 0u) {
            mem_write_bytes(t, text, (uint32_t)sizeof text);
            mem_write_bytes(c, title, (uint32_t)sizeof title);
            (void)w16_MessageBox(hwnd, t, c, 0x0040u);
        }
        w16_scratch_release(mark);
    }
    return 1;
}

