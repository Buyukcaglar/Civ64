/*
 * prov.c - the provenance switch, the planes' stores, the surface writes and the per-block shadows
 * (portable C; MODERN-02a, docs/modern-provenance-design.md 3, 4 "GDI", 8, 9 item 1; prov.h has the
 * word and the rules).
 *
 * Block shadows.  One record per first selector of the vm block allocator (vm.h vm_block_alloc: a
 * block of k tiles has k consecutive selectors, its handle is the first + 2).  A record holds the
 * block's store and the block's allocation number (VmSeg.alloc_id): vm_block_free tells this file
 * (w16_prov_block_freed) and vm_init/vm_shutdown forget every record (w16_prov_vm_reset), and a record
 * whose number is not the live block's is dropped when it is next looked up, so a reused selector
 * never shows an earlier block's words.  The store's planes cover the block's whole allocation,
 * ((ntiles - 1) << 16) + the last tile's limit + 1 words, so every address the block's selectors reach
 * has an index.  The table of records exists only while the switch is on.
 *
 * Nothing here touches emulated memory: an address is resolved through the selector table only
 * (vm_seg), never read (P0).
 */
#include <string.h>

#include "host.h"
#include "prov.h"
#include "vm.h"
#include "w16_int.h"

int w16_prov_on;

typedef struct ProvBlock {
    W16ProvStore st;
    uint32_t alloc_id;          /* the block the record describes (0: none) */
} ProvBlock;

static ProvBlock *g_blk;        /* VM_NSEL records by first selector >> 3; NULL while off */

/* ---- stores ------------------------------------------------------------------------------------- */

uint32_t *w16_prov_store_top(W16ProvStore *st)
{
    if (st == NULL) {
        return NULL;
    }
    if (st->top == NULL && st->n != 0u) {
        st->top = (uint32_t *)host_alloc((size_t)st->n * sizeof(uint32_t));
    }
    return st->top;
}

uint32_t *w16_prov_store_below(W16ProvStore *st)
{
    if (st == NULL) {
        return NULL;
    }
    if (st->below == NULL && st->n != 0u) {
        st->below = (uint32_t *)host_alloc((size_t)st->n * sizeof(uint32_t));
    }
    return st->below;
}

void w16_prov_store_free(W16ProvStore *st)
{
    if (st == NULL) {
        return;
    }
    host_free(st->top);
    host_free(st->below);
    st->top = NULL;
    st->below = NULL;
}

/* ---- surface writes ------------------------------------------------------------------------------ */

void w16_prov_fill(const W16Surf *s, const W16Rect *r, uint32_t word)
{
    W16ProvStore *st = s->prov;
    uint32_t *top;
    int32_t y;
    if (st == NULL || r->l >= r->r || r->t >= r->b) {
        return;
    }
    top = word != W16_PROV_NONE ? w16_prov_store_top(st) : st->top;
    for (y = r->t; y < r->b; y++) {
        size_t at = (size_t)y * (size_t)s->pstride + (size_t)r->l;
        int32_t x;
        if (top != NULL) {
            if (word == W16_PROV_NONE) {
                memset(top + at, 0, (size_t)(r->r - r->l) * sizeof(uint32_t));
            } else {
                for (x = 0; x < r->r - r->l; x++) {
                    top[at + (size_t)x] = word;
                }
            }
        }
        if (st->below != NULL) {
            memset(st->below + at, 0, (size_t)(r->r - r->l) * sizeof(uint32_t));
        }
    }
}

void w16_prov_put(const W16Surf *s, int32_t x, int32_t y, uint32_t word)
{
    W16ProvStore *st = s->prov;
    size_t at;
    if (st == NULL) {
        return;
    }
    at = (size_t)y * (size_t)s->pstride + (size_t)x;
    if (word != W16_PROV_NONE) {
        w16_prov_store_top(st)[at] = word;
    } else if (st->top != NULL) {
        st->top[at] = W16_PROV_NONE;
    }
    if (st->below != NULL) {
        st->below[at] = W16_PROV_NONE;
    }
}

void w16_prov_fill_chrome(const W16Surf *s, const W16Rect *r, uint32_t element, int32_t ox, int32_t oy)
{
    W16ProvStore *st = s->prov;
    uint32_t *top;
    int32_t y;
    if (st == NULL || r->l >= r->r || r->t >= r->b) {
        return;
    }
    top = w16_prov_store_top(st);
    for (y = r->t; y < r->b; y++) {
        size_t at = (size_t)y * (size_t)s->pstride;
        int32_t ey = y - oy;
        int32_t x;
        ey = ey < 0 ? 0 : ey > 0x7FF ? 0x7FF : ey;     /* clamped to the fields (header) */
        for (x = r->l; x < r->r; x++) {
            int32_t ex = x - ox;
            ex = ex < 0 ? 0 : ex > 0xFFF ? 0xFFF : ex;
            top[at + (size_t)x] = w16_prov_chrome(element, (uint32_t)ex, (uint32_t)ey);
        }
        if (st->below != NULL) {
            memset(st->below + at + (size_t)r->l, 0, (size_t)(r->r - r->l) * sizeof(uint32_t));
        }
    }
}

const char *w16_prov_chrome_name(uint32_t element)
{
    static const char *const names[W16_CHROME_COUNT] = {
        NULL, "desktop", "frame.active", "frame.inactive", "caption.active", "caption.inactive", "sysbox",
        "sysbox.open", "minbox", "minbox.pressed", "maxbox", "maxbox.pressed", "restorebox",
        "restorebox.pressed", "menubar", "menubar.hilite", "vscroll.track", "vscroll.up", "vscroll.up.pressed",
        "vscroll.down", "vscroll.down.pressed", "vscroll.thumb", "hscroll.track", "hscroll.left",
        "hscroll.left.pressed", "hscroll.right", "hscroll.right.pressed", "hscroll.thumb", "sizebox", "icon",
        "icontitle.active", "icontitle.inactive", "popup", "popup.item", "popup.item.hilite", "popup.separator",
        "popup.shadow", "button.push", "button.push.pressed", "button.default", "button.default.pressed",
        "edit.frame", "checkbox", "radio", "listbox.hilite", "listbox.focus"
    };
    return element < (uint32_t)W16_CHROME_COUNT ? names[element] : NULL;
}

/* ---- the switch -------------------------------------------------------------------------------- */

void w16_prov_enable(int on)
{
    if (on) {
        if (g_blk == NULL) {
            g_blk = (ProvBlock *)host_alloc((size_t)VM_NSEL * sizeof *g_blk);
        }
        w16_prov_on = 1;
        w16_prov_screen_desktop();            /* MODERN-11b: a screen still only the desktop */
        return;
    }
    w16_prov_on = 0;
    w16_prov_vm_reset();
    host_free(g_blk);
    g_blk = NULL;
    w16_prov_screen_free();
    w16_prov_bitmaps_free();
}

/* ---- block shadows ------------------------------------------------------------------------------- */

static void record_drop(ProvBlock *b)
{
    w16_prov_store_free(&b->st);
    b->st.n = 0u;
    b->alloc_id = 0u;
}

/* the record of the live block whose first selector is `first` (created when absent and `create`), or
 * NULL: the switch is off, first is not a live block's first selector, or no record and no create */
static ProvBlock *record(uint16_t first, int create)
{
    const VmSeg *s;
    const VmSeg *last;
    ProvBlock *b;
    if (g_blk == NULL || (s = vm_seg(first)) == NULL || s->kind != VM_SEG_BLOCK || s->first_sel != first) {
        return NULL;
    }
    b = &g_blk[first >> 3];
    if (b->alloc_id != s->alloc_id) {
        if (b->alloc_id != 0u) {
            record_drop(b);                   /* an earlier block on these selectors */
        }
        if (!create) {
            return NULL;
        }
        last = vm_seg((uint16_t)(first + 8u * (s->ntiles - 1u)));
        if (last == NULL) {
            return NULL;
        }
        b->alloc_id = s->alloc_id;
        b->st.n = ((uint32_t)(s->ntiles - 1u) << 16) + last->limit + 1u;
    }
    return b;
}

int w16_prov_addr(vptr_t p, uint16_t *first_sel, uint32_t *index)
{
    const VmSeg *s = vm_seg(VM_SEL(p));
    uint32_t tile;
    if (s == NULL || s->kind != VM_SEG_BLOCK || VM_OFF(p) > s->limit) {
        return -1;
    }
    tile = (uint32_t)(VM_SEL(p) - s->first_sel) >> 3;
    *first_sel = s->first_sel;
    *index = (tile << 16) + VM_OFF(p);
    return 0;
}

uint32_t *w16_prov_block_plane(uint16_t first_sel, int below, int create, uint32_t *n)
{
    ProvBlock *b = record(first_sel, create);
    uint32_t *pl;
    if (b == NULL) {
        return NULL;
    }
    if (create) {
        pl = below ? w16_prov_store_below(&b->st) : w16_prov_store_top(&b->st);
    } else {
        pl = below ? b->st.below : b->st.top;
    }
    if (pl != NULL && n != NULL) {
        *n = b->st.n;
    }
    return pl;
}

uint32_t w16_prov_block_get(uint16_t first_sel, uint32_t index, int below)
{
    uint32_t n = 0u;
    const uint32_t *pl = w16_prov_block_plane(first_sel, below, 0, &n);
    return (pl != NULL && index < n) ? pl[index] : W16_PROV_NONE;
}

void w16_prov_block_set(uint16_t first_sel, uint32_t index, uint32_t top, uint32_t below)
{
    ProvBlock *b = record(first_sel, top != W16_PROV_NONE || below != W16_PROV_NONE);
    uint32_t *pt;
    uint32_t *pb;
    if (b == NULL || index >= b->st.n) {
        return;
    }
    pt = top != W16_PROV_NONE ? w16_prov_store_top(&b->st) : b->st.top;
    pb = below != W16_PROV_NONE ? w16_prov_store_below(&b->st) : b->st.below;
    if (pt != NULL) {
        pt[index] = top;
    }
    if (pb != NULL) {
        pb[index] = below;
    }
}

uint32_t w16_prov_get(vptr_t p, int below)
{
    uint16_t first;
    uint32_t index;
    if (g_blk == NULL || w16_prov_addr(p, &first, &index) != 0) {
        return W16_PROV_NONE;
    }
    return w16_prov_block_get(first, index, below);
}

void w16_prov_set(vptr_t p, uint32_t top, uint32_t below)
{
    uint16_t first;
    uint32_t index;
    if (g_blk == NULL || w16_prov_addr(p, &first, &index) != 0) {
        return;
    }
    w16_prov_block_set(first, index, top, below);
}

/* ---- the memory movers (MODERN-02b) ------------------------------------------------------------ */

/* one contiguous run of index space: n words from (sfirst, si) to (dfirst, di); sfirst 0: NONE */
static void copy_run(uint16_t dfirst, uint32_t di, uint16_t sfirst, uint32_t si, uint32_t n)
{
    ProvBlock *d = record(dfirst, 0);
    ProvBlock *s = sfirst != 0u ? record(sfirst, 0) : NULL;
    int p;
    if (s != NULL && (s->st.top != NULL || s->st.below != NULL)) {
        if (d == NULL) {
            d = record(dfirst, 1);
        }
    }
    if (d == NULL || di >= d->st.n) {
        return;
    }
    if (n > d->st.n - di) {
        n = d->st.n - di;
    }
    for (p = 0; p < 2; p++) {
        const uint32_t *sp = NULL;
        uint32_t *dp;
        uint32_t k = 0u;
        if (s != NULL && si < s->st.n) {
            sp = p == 0 ? s->st.top : s->st.below;
            k = s->st.n - si < n ? s->st.n - si : n;
        }
        dp = p == 0 ? d->st.top : d->st.below;
        if (sp != NULL && dp == NULL) {
            dp = p == 0 ? w16_prov_store_top(&d->st) : w16_prov_store_below(&d->st);
        }
        if (dp == NULL) {
            continue;                         /* NONE over NONE */
        }
        if (sp != NULL) {
            memmove(dp + di, sp + si, (size_t)k * sizeof(uint32_t));
        } else {
            k = 0u;
        }
        if (k < n) {
            memset(dp + di + k, 0, (size_t)(n - k) * sizeof(uint32_t));
        }
    }
}

void w16_prov_copy(vptr_t dst, vptr_t src, uint32_t n, int huge)
{
    uint16_t dfirst;
    uint16_t sfirst = 0u;
    uint32_t di;
    uint32_t si = 0u;
    if (g_blk == NULL || n == 0u || w16_prov_addr(dst, &dfirst, &di) != 0) {
        return;
    }
    if (w16_prov_addr(src, &sfirst, &si) != 0) {
        sfirst = 0u;
    }
    if (huge) {
        copy_run(dfirst, di, sfirst, si, n);
        return;
    }
    while (n != 0u) {                         /* far: each offset wraps inside its tile */
        uint32_t room_d = 0x10000u - (di & 0xFFFFu);
        uint32_t room_s = sfirst != 0u ? 0x10000u - (si & 0xFFFFu) : room_d;
        uint32_t k = n < room_d ? n : room_d;
        k = k < room_s ? k : room_s;
        copy_run(dfirst, di, sfirst, si, k);
        n -= k;
        di = (di & 0xFFFF0000u) | ((di + k) & 0xFFFFu);
        si = (si & 0xFFFF0000u) | ((si + k) & 0xFFFFu);
    }
}

void w16_prov_fill_bytes(vptr_t dst, uint32_t n, uint32_t word)
{
    uint16_t first;
    uint32_t i;
    ProvBlock *b;
    if (g_blk == NULL || n == 0u || w16_prov_addr(dst, &first, &i) != 0 ||
        (b = record(first, word != W16_PROV_NONE)) == NULL) {
        return;
    }
    while (n != 0u) {
        uint32_t k = 0x10000u - (i & 0xFFFFu);
        uint32_t *top = word != W16_PROV_NONE ? w16_prov_store_top(&b->st) : b->st.top;
        uint32_t j;
        k = k < n ? k : n;
        for (j = 0u; j < k && i + j < b->st.n; j++) {
            if (top != NULL) {
                top[i + j] = word;
            }
            if (b->st.below != NULL) {
                b->st.below[i + j] = W16_PROV_NONE;
            }
        }
        n -= k;
        i = (i & 0xFFFF0000u) | ((i + k) & 0xFFFFu);
    }
}

void w16_prov_block_freed(uint16_t first_sel)
{
    if (g_blk != NULL && (first_sel >> 3) < VM_NSEL) {
        record_drop(&g_blk[first_sel >> 3]);
    }
}

void w16_prov_vm_reset(void)
{
    uint32_t i;
    if (g_blk == NULL) {
        return;
    }
    for (i = 0; i < VM_NSEL; i++) {
        if (g_blk[i].alloc_id != 0u || g_blk[i].st.top != NULL || g_blk[i].st.below != NULL) {
            record_drop(&g_blk[i]);
        }
    }
}

uint32_t w16_prov_block_count(void)
{
    uint32_t i;
    uint32_t n = 0u;
    if (g_blk == NULL) {
        return 0u;
    }
    for (i = 0; i < VM_NSEL; i++) {
        n += (g_blk[i].st.top != NULL || g_blk[i].st.below != NULL) ? 1u : 0u;
    }
    return n;
}
