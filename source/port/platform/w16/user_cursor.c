/*
 * user_cursor.c - USER cursors of the Win16 emulation (portable C; prompt 5.5; DESIGN.md 3.6):
 * LoadCursor and SetCursor.
 *
 * Platform facts (inferred, Windows 3.1 SDK reference): LoadCursor(hinst, name) loads the
 * cursor resource `name` of the module `hinst` the first time and returns the handle of the
 * already loaded resource afterwards; with hinst NULL it returns a predefined cursor
 * (IDC_ARROW 32512 ... IDC_ICON 32641); an unknown name returns NULL.  SetCursor(h) makes h the
 * current cursor and returns the previous one (NULL at first).
 *
 * Port scheme (DESIGN.md 3.6 "Resources"): a cursor handle is the global memory handle of a
 * block holding the cursor: for a module cursor, the RT_CURSOR resource that the
 * RT_GROUP_CURSOR directory names first (choice: Windows picks the entry that best fits the
 * display; every cursor group of the program has one entry); for a predefined cursor, a 2-byte
 * block holding its IDC number.  Blocks are allocated in first-load order, so handles are
 * deterministic.  The back ends read the current cursor with w16_current_cursor(); SetCursor
 * also hands a changed cursor to the presentation's cursor route (present_cursor, inside the
 * observer's guard; extension D3, ext-d1-draft-A.md 8.5): the RT_CURSOR resource's bytes, or the
 * IDC number of a predefined cursor, or nothing for NULL.  The visible graphics profile decides
 * what the host shows (the game's cursor through host_set_cursor, or a pointer of its own); none of
 * it changes emulated state, g_current or the result.
 * SetCursor first presents pending screen output (w16_present, throttled, read-only; prompt 5.5
 * "Presentation"), then runs the presentation tick (W16_TICK).
 */
#include "host.h"
#include "ne.h"
#include "present.h"
#include "user.h"
#include "vm.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"

#define RT_CURSOR 1u
#define RT_GROUP_CURSOR 12u
#define MAX_CURSORS 64

typedef struct LoadedCursor {
    uint16_t hinst;           /* 0 for a predefined cursor */
    uint16_t id;
    uint16_t handle;
    const uint8_t *res;       /* a module cursor: its RT_CURSOR resource in the module image */
    uint32_t res_len;
} LoadedCursor;

static LoadedCursor g_cursors[MAX_CURSORS];
static int g_ncursors;
static uint16_t g_current;

void w16_user_cursor_reset(void)
{
    g_ncursors = 0;
    g_current = 0;
}

uint16_t w16_current_cursor(void)
{
    return g_current;
}

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

/* a block holding n bytes copied from the module image (or the 2-byte IDC number) */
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

static const uint8_t *g_last_res;      /* the RT_CURSOR resource load_module_cursor found */
static uint32_t g_last_res_len;

static uint16_t load_module_cursor(uint16_t id)
{
    const NeFile *ne = ne_loaded();
    const NeResource *grp;
    const NeResource *cur;
    uint16_t count;
    uint16_t cursor_id;
    if (ne == 0) {
        return 0;
    }
    grp = ne_find_resource(ne, RT_GROUP_CURSOR, id);
    if (grp == 0 || grp->length < 6u + 14u || grp->offset + grp->length > ne->size) {
        return 0;
    }
    count = rd16(ne->data + grp->offset + 4u);
    if (count == 0u) {
        return 0;
    }
    /* first CURSORDIRENTRY: width, height, planes, bitcount (2 each), bytes (4), id (2) */
    cursor_id = rd16(ne->data + grp->offset + 6u + 12u);
    cur = ne_find_resource(ne, RT_CURSOR, cursor_id);
    if (cur == 0 || cur->offset + cur->length > ne->size || cur->length == 0u) {
        return 0;
    }
    g_last_res = ne->data + cur->offset;
    g_last_res_len = cur->length;
    return new_block(ne->data + cur->offset, cur->length);
}

uint16_t w16_LoadCursor(uint16_t hinst, vptr_t pszCursor)
{
    uint16_t id;
    uint16_t h;
    int i;
    if (VM_SEL(pszCursor) != 0u) {
        return 0;     /* named cursors: the program loads none (every call uses an integer id) */
    }
    id = VM_OFF(pszCursor);
    for (i = 0; i < g_ncursors; i++) {
        if (g_cursors[i].hinst == hinst && g_cursors[i].id == id) {
            return g_cursors[i].handle;
        }
    }
    if (hinst == 0u) {
        uint8_t idc[2];
        if (id < 32512u || id > 32650u) {
            return 0;
        }
        idc[0] = (uint8_t)(id & 0xFFu);
        idc[1] = (uint8_t)(id >> 8);
        h = new_block(idc, 2u);
        g_last_res = NULL;
        g_last_res_len = 0u;
    } else {
        h = load_module_cursor(id);
    }
    if (h == 0u || g_ncursors == MAX_CURSORS) {
        return h;
    }
    g_cursors[g_ncursors].hinst = hinst;
    g_cursors[g_ncursors].id = id;
    g_cursors[g_ncursors].handle = h;
    g_cursors[g_ncursors].res = g_last_res;
    g_cursors[g_ncursors].res_len = g_last_res_len;
    g_ncursors++;
    return h;
}

uint16_t w16_SetCursor(uint16_t hcur)
{
    uint16_t prev = g_current;
    int i;
    w16_present(0);
    W16_TICK();
    g_current = hcur;
    if (hcur != prev) {
        W16_OBS_CURSOR(hcur, prev);
        for (i = 0; i < g_ncursors && g_cursors[i].handle != hcur; i++) {
        }
        if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_CURSOR)) {
            if (i < g_ncursors) {
                present_cursor(g_cursors[i].res, g_cursors[i].res_len,
                               g_cursors[i].hinst == 0u ? g_cursors[i].id : 0u);
            } else {
                present_cursor(NULL, 0u, 0u);
            }
            W16_OBS_GUARD_END();
        }
    }
    return prev;
}

#if CIV_OBSERVER
/* the read-only accessor for the observer's query (w16_obs.c w16q_cursor; draft A 5.2): the module
 * and resource id of a loaded cursor, or 0 and the IDC number of a predefined one; 0, or -1 when h
 * was not loaded by LoadCursor */
int w16_cursor_info(uint16_t h, uint16_t *hinst, uint16_t *id)
{
    int i;
    for (i = 0; i < g_ncursors; i++) {
        if (g_cursors[i].handle == h) {
            *hinst = g_cursors[i].hinst;
            *id = g_cursors[i].id;
            return 0;
        }
    }
    *hinst = 0u;
    *id = 0u;
    return -1;
}
#endif
