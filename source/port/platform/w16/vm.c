/*
 * vm.c - emulated 16-bit memory, registers, stack and frames (see vm.h, DESIGN.md section 3).
 * Portable C.
 */
#define VM_ACCESS_FUNCTIONS 1   /* MODERN-37: the accessors as functions here (vm.h) */
#include <string.h>

#include "host.h"
#include "vm.h"
#include "w16_obs.h"

/* MODERN-02a (prov.c): the provenance shadows follow the blocks (docs/modern-provenance-design.md 3) */
void w16_prov_block_freed(uint16_t first_sel);
void w16_prov_vm_reset(void);

VmSeg vm_segs[VM_NSEL];
VmCpu cpu;
uint32_t vm_site;
uint32_t vm_stop_entry;

/* callers' statement sites, saved by fr_enter and restored by fr_leave (finding m4) */
#define VM_SITE_STACK 4096u
static uint32_t g_site_stack[VM_SITE_STACK];
static uint32_t g_site_depth;

/* the control words fr_enter pushed per frame (return address, saved BP word, saved DS):
 * fr_leave stops with a fault when a copy overran one of them (FIDELITY F33) */
typedef struct FrameCtl {
    uint32_t ra;
    uint16_t bp_word;
    uint16_t ds;
#if CIV_CHECKED
    uint64_t steps;     /* vm_steps at fr_enter (vm_frame_steps) */
    uint8_t in_api;     /* the caller's g_in_api, restored by fr_leave */
#endif
} FrameCtl;
static FrameCtl g_ctl_stack[VM_SITE_STACK];

#if CIV_CHECKED
/* last writer of every DGROUP byte (vm.h VmWriteInfo): the site field holds the entered
 * function's address for VM_WR_PROLOG */
typedef struct Writer {
    uint64_t steps;
    uint32_t site;
    uint8_t kind;
} Writer;
static Writer g_writer[0x10000];
static uint8_t g_in_api;        /* inside an API call's platform code (VM_API_ENTER..LEAVE) */
static uint32_t g_prolog_fn;    /* nonzero while fr_enter writes a frame: the function */
/* the SP of the API calls: SP falls strictly as the step rises (an entry whose SP is not above
 * a later call's SP can never decide api_after, so the later call drops it) */
#define VM_API_SP_MAX 8192u
typedef struct ApiSp {
    uint64_t steps;
    uint16_t sp;
} ApiSp;
static ApiSp g_api_sp[VM_API_SP_MAX];
static uint32_t g_api_sp_n;
/* the latest API calls (a ring), for the closest call above a probed byte */
#define VM_API_LOG 262144u
typedef struct ApiLog {
    uint64_t steps;
    uint32_t site;
    uint16_t sp;
} ApiLog;
static ApiLog g_api_log[VM_API_LOG];
static uint64_t g_api_log_n;     /* calls logged since vm_init */

static void note_write(uint16_t off, uint32_t n)
{
    uint8_t kind = g_prolog_fn != 0u ? (uint8_t)VM_WR_PROLOG
                   : g_in_api ? (uint8_t)VM_WR_PLATFORM : (uint8_t)VM_WR_CODE;
    uint32_t site = g_prolog_fn != 0u ? g_prolog_fn : vm_site;
    uint32_t i;
    for (i = 0u; i < n && (uint32_t)off + i < 0x10000u; i++) {
        Writer *w = &g_writer[(uint32_t)off + i];
        w->steps = vm_steps;
        w->site = site;
        w->kind = kind;
    }
}

void vm_api_enter(void)
{
    W16_OBS_FORBID("API call");
    while (g_api_sp_n > 0u && g_api_sp[g_api_sp_n - 1u].sp <= cpu.sp) {
        g_api_sp_n--;
    }
    if (g_api_sp_n < VM_API_SP_MAX) {
        g_api_sp[g_api_sp_n].steps = vm_steps;
        g_api_sp[g_api_sp_n].sp = cpu.sp;
        g_api_sp_n++;
    }
    {
        ApiLog *e = &g_api_log[g_api_log_n % VM_API_LOG];
        e->steps = vm_steps;
        e->site = vm_site;
        e->sp = cpu.sp;
        g_api_log_n++;
    }
    g_in_api = 1u;
}

void vm_api_leave(void)
{
    g_in_api = 0u;
}

void vm_last_write(uint16_t off, VmWriteInfo *out)
{
    const Writer *w = &g_writer[off];
    uint32_t lo = 0u;
    uint32_t hi = g_api_sp_n;
    out->steps = w->steps;
    out->site = w->site;
    out->kind = w->kind;
    /* the first API call after the write has the highest SP of all later ones */
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2u;
        if (g_api_sp[mid].steps > w->steps) {
            hi = mid;
        } else {
            lo = mid + 1u;
        }
    }
    out->api_after = (uint8_t)(lo < g_api_sp_n && g_api_sp[lo].sp > off);
    out->api_dist = 0u;
    out->api_site = 0u;
    out->api_calls = 0u;
    out->api_exact = 1u;
    if (out->api_after) {
        uint64_t k = g_api_log_n;
        uint32_t best = 0x10000u;
        while (k > 0u) {
            const ApiLog *e = &g_api_log[(k - 1u) % VM_API_LOG];
            if (g_api_log_n - k >= VM_API_LOG) {
                out->api_exact = 0u;
                break;
            }
            if (e->steps <= w->steps) {
                break;
            }
            if (e->sp > off) {
                out->api_calls++;
                if ((uint32_t)(e->sp - off) < best) {
                    best = (uint32_t)(e->sp - off);
                    out->api_site = e->site;
                }
            }
            k--;
        }
        out->api_dist = (uint16_t)(best & 0xFFFFu);
    }
}

uint64_t vm_frame_steps(void)
{
    if (g_site_depth == 0u || g_site_depth > VM_SITE_STACK) {
        return 0u;
    }
    return g_ctl_stack[g_site_depth - 1u].steps;
}
#endif

#if CIV_CHECKED
/* function coverage (checked build): the descriptors that fr_enter saw since the last report;
 * an open-addressed set that vm_init keeps and vm_shutdown reports to the host and empties */
#define VM_COVER_SLOTS 4096u
static const FrameDesc *g_cover[VM_COVER_SLOTS];

static void cover(const FrameDesc *fd)
{
    uint32_t h = (uint32_t)((fd->addr * 2654435761u) >> 20) & (VM_COVER_SLOTS - 1u);
    uint32_t n;
    for (n = 0u; n < VM_COVER_SLOTS; n++) {
        if (g_cover[h] == fd) {
            return;
        }
        if (g_cover[h] == NULL) {
            g_cover[h] = fd;
            return;
        }
        h = (h + 1u) & (VM_COVER_SLOTS - 1u);
    }
}

void vm_cover(const FrameDesc *fd)
{
    cover(fd);
}

static void cover_report(void)
{
    uint32_t i;
    for (i = 0u; i < VM_COVER_SLOTS; i++) {
        if (g_cover[i] != NULL) {
            host_coverage(g_cover[i]->addr, g_cover[i]->name);
            g_cover[i] = NULL;
        }
    }
}
#endif

static VmFaultHandler g_fault_handler;
static uint16_t g_next_dyn_sel = VM_SEL_DYN_FIRST;
static uint32_t g_next_alloc_id = 1;
static uint32_t g_free_seq;
/* MODERN-37: the released tiles in release order (fq_push, fq_oldest below) */
#define VM_FREEQ (2u * VM_NSEL)
typedef struct VmFreeQ {
    uint16_t sel;
    uint32_t at;                    /* its freed_at */
} VmFreeQ;
static VmFreeQ g_freeq[VM_FREEQ];
static uint32_t g_fq_head;          /* first entry (mod VM_FREEQ) */
static uint32_t g_fq_n;             /* entries */

void vm_set_fault_handler(VmFaultHandler h)
{
    g_fault_handler = h;
}

uint64_t vm_steps;
static VmStepFn g_step_fn;

void vm_set_step_fn(VmStepFn fn)
{
    g_step_fn = fn;
}

void vm_step(uint32_t site)
{
    W16_OBS_FORBID("vm_step");
    if (site != VM_STEP_API) {
        vm_site = site;
    }
    vm_steps++;
    if (g_step_fn != NULL) {
        g_step_fn(site);
    }
}

void vm_fault(int kind, uint32_t address, const char *what)
{
    if (g_fault_handler != NULL) {
        g_fault_handler(kind, address, vm_site, what);
    }
    host_fault(kind, address, vm_site, what);
}

VmOobHit vm_oob_hits[VM_OOB_MAX];
uint32_t vm_oob_count;
uint32_t vm_oob_lost;

static void vm_oob_record(uint32_t a, uint32_t obj, uint32_t what, uint32_t index)
{
    uint32_t i;
    for (i = 0; i < vm_oob_count; i++) {
        if (vm_oob_hits[i].site == vm_site && vm_oob_hits[i].obj == obj &&
            vm_oob_hits[i].what == what) {
            vm_oob_hits[i].count++;
            return;
        }
    }
    if (vm_oob_count < VM_OOB_MAX) {
        vm_oob_hits[vm_oob_count].site = vm_site;
        vm_oob_hits[vm_oob_count].addr = a;
        vm_oob_hits[vm_oob_count].obj = obj;
        vm_oob_hits[vm_oob_count].what = what;
        vm_oob_hits[vm_oob_count].index = index;
        vm_oob_hits[vm_oob_count].count = 1u;
        vm_oob_count++;
    } else {
        vm_oob_lost++;
    }
}

uint32_t acc_chk(uint32_t a, uint32_t obj, uint32_t size, uint32_t width)
{
    uint32_t off = VM_OFF(a);
    uint32_t base = VM_OFF(obj);
    W16_OBS_FORBID("acc_chk");
    if (VM_SEL(a) != VM_SEL(obj) || off < base || off + width > base + size) {
        vm_oob_record(a, obj, (uint32_t)VM_OOB_EXTENT, 0u);
    }
    return a;
}

void acc_chk_index(uint32_t a, uint32_t obj, uint32_t i, uint32_t n, uint32_t what)
{
    if (i >= n) {
        vm_oob_record(a, obj, what, i);
    }
}

uint32_t vm_round_limit(uint32_t size)
{
    uint32_t r;
    if (size == 0u) {
        size = 1u;
    }
    r = (size + (VM_GRANULE - 1u)) & ~(uint32_t)(VM_GRANULE - 1u);
    if (r > 0x10000u) {
        r = 0x10000u;
    }
    return r - 1u;
}

void vm_init(void)
{
    vm_shutdown();
    memset(&cpu, 0, sizeof cpu);
    cpu.ds = (uint16_t)VM_SEL_DGROUP;
    cpu.sp = (uint16_t)VM_STACK_TOP;
    cpu.sp_min = cpu.sp;
    g_next_dyn_sel = (uint16_t)VM_SEL_DYN_FIRST;
    g_next_alloc_id = 1u;
    g_free_seq = 0u;
    g_fq_head = 0u;                           /* MODERN-37: the released-tile queue */
    g_fq_n = 0u;
    vm_site = 0u;
    vm_steps = 0u;
    g_site_depth = 0u;
    vm_oob_count = 0u;
    vm_oob_lost = 0u;
#if CIV_CHECKED
    memset(g_writer, 0, sizeof g_writer);
    g_in_api = 0u;
    g_prolog_fn = 0u;
    g_api_sp_n = 0u;
    g_api_log_n = 0u;
#endif
}

void vm_shutdown(void)
{
    uint32_t i;
#if CIV_CHECKED
    cover_report();
#endif
    w16_prov_vm_reset();                      /* MODERN-02a: every block shadow goes */
    for (i = 0; i < VM_NSEL; i++) {
        VmSeg *s = &vm_segs[i];
        /* the tiles of a block share one host allocation that starts at its first tile;
         * released blocks have none */
        if (s->base != NULL && (s->kind == VM_SEG_DATA || s->kind == VM_SEG_SCRATCH ||
                                (s->kind == VM_SEG_BLOCK && s->first_sel == (uint16_t)(i * 8u)))) {
            host_free(s->base);
        }
        memset(s, 0, sizeof *s);
    }
}

VmSeg *vm_seg(uint16_t sel)
{
    if ((sel & 7u) != 0u || sel >= VM_SEL_DYN_LIMIT) {
        return NULL;
    }
    return &vm_segs[sel >> 3];
}

int vm_verr(uint16_t sel)
{
    const VmSeg *s = vm_seg(sel);
    return s != NULL && (s->kind == VM_SEG_CODE || s->kind == VM_SEG_DATA ||
                         s->kind == VM_SEG_BLOCK || s->kind == VM_SEG_SCRATCH);
}

int vm_define_segment(uint16_t sel, int kind, const uint8_t *image, uint32_t image_len,
                      uint32_t alloc_size)
{
    VmSeg *s = vm_seg(sel);
    if (s == NULL || s->kind != VM_SEG_FREE) {
        return -1;
    }
    s->kind = (uint16_t)kind;
    s->first_sel = sel;
    s->ntiles = 1;
    s->block_size = alloc_size;
    if (kind == VM_SEG_CODE) {
        s->limit = vm_round_limit(alloc_size);
        s->base = NULL;
        return 0;
    }
    s->limit = vm_round_limit(alloc_size);
    s->base = (uint8_t *)host_alloc((size_t)s->limit + 1u);
    if (image != NULL && image_len != 0u) {
        if (image_len > s->limit + 1u) {
            image_len = s->limit + 1u;
        }
        memcpy(s->base, image, image_len);
    }
    return 0;
}

/* ---- global blocks ------------------------------------------------------------------------- */

/* MODERN-37: the released tiles in release order (vm_block_free appends a block's tiles, lowest selector first), for
 * vm_oldest_released_run(1): its answer, the released selector of the oldest release (the lowest of that release),
 * is the first entry whose selector is still released by that release (an entry whose selector was taken again
 * since is skipped, and dropped at the front).  Every released selector has its entry: a full queue drops the stale
 * entries, keeping the order; then it holds at most one entry a selector.  vm_init empties it (g_freeq above). */

static int fq_live(const VmFreeQ *q)
{
    const VmSeg *s = &vm_segs[q->sel >> 3];
    return s->kind == VM_SEG_FREED && s->freed_at == q->at;
}

static void fq_push(uint16_t sel, uint32_t at)
{
    if (g_fq_n == VM_FREEQ) {
        uint32_t i;
        uint32_t k = 0u;
        for (i = 0u; i < g_fq_n; i++) {           /* the stale entries dropped, the order kept */
            VmFreeQ q = g_freeq[(g_fq_head + i) % VM_FREEQ];
            if (fq_live(&q)) {
                g_freeq[(g_fq_head + k) % VM_FREEQ] = q;
                k++;
            }
        }
        g_fq_n = k;
    }
    g_freeq[(g_fq_head + g_fq_n) % VM_FREEQ].sel = sel;
    g_freeq[(g_fq_head + g_fq_n) % VM_FREEQ].at = at;
    g_fq_n++;
}

/* the oldest released single tile (vm_oldest_released_run(1)), 0 if none */
static uint16_t fq_oldest(void)
{
    while (g_fq_n != 0u && !fq_live(&g_freeq[g_fq_head])) {
        g_fq_head = (g_fq_head + 1u) % VM_FREEQ;
        g_fq_n--;
    }
    return g_fq_n != 0u ? g_freeq[g_fq_head].sel : 0u;
}

/* the k consecutive released selectors whose latest release is the oldest; 0 if none */
static uint16_t vm_oldest_released_run(uint32_t ntiles)
{
    uint32_t first;
    uint16_t best = 0u;
    uint32_t best_age = 0u;
    for (first = VM_SEL_DYN_FIRST; first + ntiles * 8u <= VM_SEL_DYN_END; first += 8u) {
        uint32_t t;
        uint32_t newest = 0u;
        for (t = 0; t < ntiles; t++) {
            const VmSeg *s = &vm_segs[(first >> 3) + t];
            if (s->kind != VM_SEG_FREED) {
                break;
            }
            if (s->freed_at > newest) {
                newest = s->freed_at;
            }
        }
        if (t == ntiles && (best == 0u || newest < best_age)) {
            best = (uint16_t)first;
            best_age = newest;
        }
    }
    return best;
}

uint16_t vm_block_alloc(uint32_t size, uint16_t flags, uint16_t *out_handle)
{
    uint32_t ntiles;
    uint32_t total;
    uint32_t t;
    uint16_t first;
    uint8_t *mem;
    W16_OBS_FORBID_ALLOC("selector allocation");
    if (size == 0u) {
        size = 1u;
    }
    ntiles = (size + 0xFFFFu) >> 16;
    if (ntiles > (VM_SEL_DYN_END - VM_SEL_DYN_FIRST) / 8u) {
        return 0;
    }
    if ((uint32_t)g_next_dyn_sel + ntiles * 8u <= VM_SEL_DYN_END) {
        first = g_next_dyn_sel;
        g_next_dyn_sel = (uint16_t)(g_next_dyn_sel + ntiles * 8u);
        for (t = 0; t < ntiles; t++) {
            if (vm_segs[(first >> 3) + t].kind != VM_SEG_FREE) {
                vm_fault(VM_FAULT_INTERNAL, VM_PTR(first + 8u * t, 0u),
                         "never-used selector already in use");
            }
        }
    } else {
        first = ntiles == 1u ? fq_oldest() : vm_oldest_released_run(ntiles);   /* MODERN-37 */
#if CIV_CHECKED
        if (ntiles == 1u && first != vm_oldest_released_run(1u)) {
            vm_fault(VM_FAULT_INTERNAL, VM_PTR(first, 0u), "released-tile queue differs from the scan");
        }
#endif
        if (first == 0u) {
            return 0;
        }
    }
    /* the rounded size of the last tile defines its limit */
    total = ((ntiles - 1u) << 16) + vm_round_limit(size - ((ntiles - 1u) << 16)) + 1u;
    mem = (uint8_t *)host_alloc((size_t)total);
    for (t = 0; t < ntiles; t++) {
        VmSeg *s = &vm_segs[(first >> 3) + t];
        uint32_t remain = size - (t << 16);
        memset(s, 0, sizeof *s);
        s->kind = VM_SEG_BLOCK;
        s->base = mem + ((size_t)t << 16);
        s->limit = (t + 1u < ntiles) ? 0xFFFFu : vm_round_limit(remain);
        s->first_sel = first;
        s->ntiles = (uint16_t)ntiles;
        s->block_size = size;
        s->alloc_id = g_next_alloc_id;
        s->handle = (uint16_t)(first + 2u);
        s->flags = flags;
        s->lock_count = 0;
    }
    g_next_alloc_id++;
    if (out_handle != NULL) {
        *out_handle = (uint16_t)(first + 2u);
    }
    return first;
}

int vm_block_free(uint16_t sel)
{
    VmSeg *s = vm_seg(sel);
    uint32_t t;
    uint32_t n;
    uint16_t first;
    if (s == NULL || s->kind != VM_SEG_BLOCK) {
        return -1;
    }
    first = s->first_sel;
    s = &vm_segs[first >> 3];
    n = s->ntiles;
    host_free(s->base);                       /* one host allocation per block */
    w16_prov_block_freed(first);              /* MODERN-02a: and its provenance shadow */
    g_free_seq++;
    for (t = 0; t < n; t++) {
        VmSeg *x = &vm_segs[(first >> 3) + t];
        uint32_t id = x->alloc_id;
        memset(x, 0, sizeof *x);
        x->kind = VM_SEG_FREED;               /* quarantined: every access faults */
        x->first_sel = first;
        x->ntiles = (uint16_t)n;
        x->alloc_id = id;
        x->freed_at = g_free_seq;
        fq_push((uint16_t)(first + 8u * t), g_free_seq);   /* MODERN-37 */
    }
    return 0;
}

uint32_t vm_block_frees(void)
{
    return g_free_seq;
}

uint16_t vm_handle_to_sel(uint16_t handle)
{
    VmSeg *s;
    uint16_t sel = (uint16_t)(handle - 2u);
    if ((handle & 7u) != 2u) {
        return 0;
    }
    s = vm_seg(sel);
    if (s == NULL || s->kind != VM_SEG_BLOCK || s->first_sel != sel) {
        return 0;
    }
    return sel;
}

uint16_t vm_sel_to_handle(uint16_t sel)
{
    VmSeg *s = vm_seg(sel);
    if (s == NULL || s->kind != VM_SEG_BLOCK) {
        return 0;
    }
    return s->handle;
}

/* ---- access ---------------------------------------------------------------------------------- */
/* vm_fault does not return; should a handler ever return, accesses land in this zeroed buffer,
 * which is large enough for every access (mem_host callers ask for at most one tile) */
static uint8_t g_dummy[0x10000];

static uint8_t *vm_resolve(vptr_t p, uint32_t n, int write)
{
    uint16_t sel = VM_SEL(p);
    uint16_t off = VM_OFF(p);
    VmSeg *s;
    (void)write;
    if (sel == 0u) {
        vm_fault(VM_FAULT_NULLSEL, p, "null selector");
        return g_dummy;
    }
    s = vm_seg(sel);
    if (s == NULL || s->kind == VM_SEG_FREE || s->kind == VM_SEG_FREED) {
        vm_fault(VM_FAULT_BADSEL, p, "invalid selector");
        return g_dummy;
    }
    if (s->kind == VM_SEG_CODE) {
        vm_fault(VM_FAULT_CODESEL, p, "data access through a code selector");
        return g_dummy;
    }
    if ((uint32_t)off + n - 1u > s->limit) {
        vm_fault(VM_FAULT_LIMIT, p, "offset beyond the selector limit");
        return g_dummy;
    }
#if CIV_CHECKED
#if CIV_OBSERVER
    if (write) {
        W16_OBS_FORBID("emulated write");
        vm_obs_writes++;
    }
#endif
    if (write && sel == VM_SEL_DGROUP) {
        note_write(off, n);
    }
#endif
    return s->base + off;
}

/* MODERN-37: vm_resolve's own path for an access that cannot fault (a data, block or scratch selector and an offset
 * within its limit), inline in the accessors the core calls for every byte it reads; anything else, and a Checked
 * build's writes (their bookkeeping), go through vm_resolve as before */
static inline uint8_t *vm_at(vptr_t p, uint32_t n, int write)
{
    uint16_t sel = VM_SEL(p);
    uint16_t off = VM_OFF(p);
#if CIV_CHECKED
    if (write) {
        return vm_resolve(p, n, 1);
    }
#endif
    if (sel != 0u && (sel & 7u) == 0u && sel < VM_SEL_DYN_LIMIT) {
        const VmSeg *s = &vm_segs[sel >> 3];
        if (s->kind != VM_SEG_FREE && s->kind != VM_SEG_FREED && s->kind != VM_SEG_CODE &&
            (uint32_t)off + n - 1u <= s->limit) {
            return s->base + off;
        }
    }
    return vm_resolve(p, n, write);
}

uint8_t *vm_access(vptr_t p, uint32_t n, int write)
{
    return vm_resolve(p, n, write);
}

const uint8_t *mem_span_rd(vptr_t p, uint32_t n)
{
    uint16_t sel = VM_SEL(p);
    uint16_t off = VM_OFF(p);
    if (n != 0u && sel != 0u && (sel & 7u) == 0u && sel < VM_SEL_DYN_LIMIT) {
        const VmSeg *s = &vm_segs[sel >> 3];
        if (s->kind != VM_SEG_FREE && s->kind != VM_SEG_FREED && s->kind != VM_SEG_CODE &&
            (uint32_t)off + n - 1u <= s->limit) {
            return s->base + off;
        }
    }
    return NULL;
}

uint8_t mem_rd8(vptr_t p)
{
    return *vm_at(p, 1u, 0);
}

uint16_t mem_rd16(vptr_t p)
{
    const uint8_t *b = vm_at(p, 2u, 0);
    return (uint16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
}

uint32_t mem_rd32(vptr_t p)
{
    const uint8_t *b = vm_at(p, 4u, 0);
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

void mem_wr8(vptr_t p, uint8_t v)
{
    *vm_at(p, 1u, 1) = v;
}

void mem_wr16(vptr_t p, uint16_t v)
{
    uint8_t *b = vm_at(p, 2u, 1);
    b[0] = (uint8_t)(v & 0xFFu);
    b[1] = (uint8_t)(v >> 8);
}

void mem_wr32(vptr_t p, uint32_t v)
{
    uint8_t *b = vm_at(p, 4u, 1);
    b[0] = (uint8_t)(v & 0xFFu);
    b[1] = (uint8_t)((v >> 8) & 0xFFu);
    b[2] = (uint8_t)((v >> 16) & 0xFFu);
    b[3] = (uint8_t)(v >> 24);
}

uint8_t *mem_host(vptr_t p, uint32_t n)
{
    if (n > 0x10000u) {
        vm_fault(VM_FAULT_INTERNAL, p, "mem_host span larger than a tile");
        n = 0x10000u;
    }
    return vm_resolve(p, n == 0u ? 1u : n, 1);
}

void mem_copy(vptr_t dst, vptr_t src, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        mem_wr8(fp_add(dst, i), mem_rd8(fp_add(src, i)));
    }
}

void mem_fill(vptr_t dst, uint8_t v, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        mem_wr8(fp_add(dst, i), v);
    }
}

void mem_read_bytes(vptr_t src, void *dst, uint32_t n)
{
    uint8_t *d = (uint8_t *)dst;
    uint32_t i;
    for (i = 0; i < n; i++) {
        d[i] = mem_rd8(fp_add(src, i));
    }
}

void mem_write_bytes(vptr_t dst, const void *src, uint32_t n)
{
    const uint8_t *s = (const uint8_t *)src;
    uint32_t i;
    for (i = 0; i < n; i++) {
        mem_wr8(fp_add(dst, i), s[i]);
    }
}

/* ---- huge pointers ------------------------------------------------------------------------- */
vptr_t hp_add(vptr_t p, int32_t delta)
{
    /* linear = (sel >> AHSHIFT) * 65536 + off, computed modulo 2^32 */
    uint32_t lin = ((uint32_t)(VM_SEL(p) >> VM_AHSHIFT) << 16) + VM_OFF(p);
    uint32_t sel;
    lin += (uint32_t)delta;
    sel = (lin >> 16) << VM_AHSHIFT;
    return VM_PTR(sel, lin & 0xFFFFu);
}

int32_t hp_sub(vptr_t a, vptr_t b)
{
    /* as PicDecompress 10B8:1776..1788 computes it: `shr` of each selector by AHSHIFT, then
     * sub offA,offB / sbb tileA,tileB, i.e. the difference of the two linear values
     * (sel >> AHSHIFT) * 65536 + off modulo 2^32.  For the port's selectors (multiples of 8,
     * DESIGN 3.1) this equals ((selA - selB) >> AHSHIFT) << 16 plus (offA - offB). */
    uint32_t la = ((uint32_t)(VM_SEL(a) >> VM_AHSHIFT) << 16) | VM_OFF(a);
    uint32_t lb = ((uint32_t)(VM_SEL(b) >> VM_AHSHIFT) << 16) | VM_OFF(b);
    return vm_s32(la - lb);
}

int hp_cmp(vptr_t a, vptr_t b)
{
    return (a < b) ? -1 : (a > b) ? 1 : 0;
}

/* ---- stack ----------------------------------------------------------------------------------- */
static void stk_check(void)
{
    if (cpu.sp < cpu.sp_min) {
        cpu.sp_min = cpu.sp;
    }
    if (cpu.sp < VM_STACK_BOTTOM) {
#if CIV_CHECKED
        vm_fault(VM_FAULT_STACK, SS_PTR(cpu.sp), "emulated stack overflow into DGROUP BSS");
#endif
    }
}

void stk_push16(uint16_t v)
{
    cpu.sp = (uint16_t)(cpu.sp - 2u);
    stk_check();
    mem_wr16(SS_PTR(cpu.sp), v);
}

void stk_push32(uint32_t v)
{
    stk_push16((uint16_t)(v >> 16));
    stk_push16((uint16_t)(v & 0xFFFFu));
}

uint16_t stk_pop16(void)
{
    uint16_t v = mem_rd16(SS_PTR(cpu.sp));
    cpu.sp = (uint16_t)(cpu.sp + 2u);
    return v;
}

void stk_drop(uint16_t nbytes)
{
    cpu.sp = (uint16_t)(cpu.sp + nbytes);
}

void stk_reserve(uint16_t nbytes)
{
    cpu.sp = (uint16_t)(cpu.sp - nbytes);
    stk_check();
}

/* ---- the observer's probes (ext-d1-draft-A.md 4.1) ------------------------------------------- */
#if CIV_OBSERVER
#if CIV_CHECKED
uint64_t vm_obs_writes;
uint64_t vm_obs_allocs;
#endif

/* open addressing over 2,048 slots with at most 256 entries (load at most 1/8), keyed by the
 * function's SSSS:OOOO with the multiplier of the checked coverage set; linear probing; a run
 * without probes pays the load and test of g_nprobes in fr_enter and fr_leave */
#define VM_PROBE_SLOTS 2048u
typedef struct VmProbeSlot {
    uint32_t addr;              /* 0: empty */
    uint16_t id;
    uint8_t phases;
} VmProbeSlot;
static VmProbeSlot g_probe[VM_PROBE_SLOTS];
static uint32_t g_nprobes;
static VmProbeFn g_probe_fn;

static const VmProbeSlot *probe_find(uint32_t addr)
{
    uint32_t h = (uint32_t)((addr * 2654435761u) >> 21) & (VM_PROBE_SLOTS - 1u);
    while (g_probe[h].addr != 0u) {
        if (g_probe[h].addr == addr) {
            return &g_probe[h];
        }
        h = (h + 1u) & (VM_PROBE_SLOTS - 1u);
    }
    return NULL;
}

int vm_probe_install(const uint32_t *addr, const uint8_t *phases, uint32_t n, VmProbeFn fn)
{
    uint32_t i;
    memset(g_probe, 0, sizeof g_probe);
    g_nprobes = 0u;
    g_probe_fn = NULL;
    if (n > VM_PROBE_MAX || (n > 0u && fn == NULL)) {
        return -1;
    }
    for (i = 0u; i < n; i++) {
        uint32_t h = (uint32_t)((addr[i] * 2654435761u) >> 21) & (VM_PROBE_SLOTS - 1u);
        if (addr[i] == 0u || probe_find(addr[i]) != NULL) {
            memset(g_probe, 0, sizeof g_probe);
            return -1;
        }
        while (g_probe[h].addr != 0u) {
            h = (h + 1u) & (VM_PROBE_SLOTS - 1u);
        }
        g_probe[h].addr = addr[i];
        g_probe[h].id = (uint16_t)i;
        g_probe[h].phases = phases[i];
    }
    g_probe_fn = fn;
    g_nprobes = n;
    return 0;
}

uint32_t vm_probe_count(void)
{
    return g_nprobes;
}

/* the probe function inside the observer's guard: re-entry is a fault in Checked builds and the
 * call is dropped in Release (w16_obs.c) */
static void probe_call(const VmProbeSlot *p, uint8_t phase, const FrameDesc *fd, uint32_t ra,
                       uint16_t bp, uint16_t sp)
{
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_PROBE, p->id)) {
        g_probe_fn(p->id, phase, fd, ra, bp, sp);
        W16_OBS_GUARD_END();
    }
}
#endif

/* ---- frames ---------------------------------------------------------------------------------- */
uint16_t fr_enter(const FrameDesc *fd, uint32_t ra)
{
    uint32_t i;
    W16_OBS_FORBID("fr_enter");
    if (vm_stop_entry != 0u && fd->addr == vm_stop_entry) {
        vm_fault(VM_FAULT_INTERNAL, fd->addr, "stop at function entry (vm_stop_entry)");
    }
    if (fd->kind == FR_JUMP) {
        vm_fault(VM_FAULT_INTERNAL, fd->addr, "fr_enter of a tail-jump stub");
    }
#if CIV_CHECKED
    cover(fd);
#endif
    if (g_site_depth < VM_SITE_STACK) {
        g_site_stack[g_site_depth] = vm_site;
        g_ctl_stack[g_site_depth].ra = fd->far_ret ? ra : (ra & 0xFFFFu);
        g_ctl_stack[g_site_depth].bp_word = 0u;
        g_ctl_stack[g_site_depth].ds = cpu.ds;
#if CIV_CHECKED
        g_ctl_stack[g_site_depth].steps = vm_steps;
        g_ctl_stack[g_site_depth].in_api = g_in_api;
#endif
    }
#if CIV_CHECKED
    g_in_api = 0u;
    g_prolog_fn = fd->addr;
#endif
    g_site_depth++;
    if (fd->far_ret) {
        stk_push32(ra);
    } else {
        stk_push16((uint16_t)(ra & 0xFFFFu));
    }
    switch (fd->kind) {
    case FR_WIN_FAR:
    case FR_FAR_BP:
        stk_push16((uint16_t)(cpu.bp + 1u));
        cpu.bp = cpu.sp;
        break;
    case FR_BP:
        stk_push16(cpu.bp);
        cpu.bp = cpu.sp;
        break;
    default:
        break;
    }
    if (g_site_depth - 1u < VM_SITE_STACK && fd->kind != FR_NONE) {
        g_ctl_stack[g_site_depth - 1u].bp_word = mem_rd16(SS_PTR(cpu.bp));
    }
    if (fd->push_ds) {
        stk_push16(cpu.ds);
    }
    cpu.sp = (uint16_t)(cpu.sp - fd->locals);
    stk_check();
    for (i = 0; i < fd->nregs; i++) {
        switch (fd->regs[i]) {
        case FRR_SI:
            stk_push16(cpu.si);
            break;
        case FRR_DI:
            stk_push16(cpu.di);
            break;
        case FRR_DS:
            stk_push16(cpu.ds);
            break;
        default:
            break;
        }
    }
#if CIV_CHECKED
    g_prolog_fn = 0u;
#endif
#if CIV_OBSERVER
    /* the entry probe: the frame is complete, so the arguments lie at obs_arg_base (w16_obs.c) */
    if (g_nprobes != 0u) {
        const VmProbeSlot *p = probe_find(fd->addr);
        if (p != NULL && (p->phases & VM_PROBE_ENTER) != 0u) {
            probe_call(p, VM_PROBE_ENTER, fd, fd->far_ret ? ra : (ra & 0xFFFFu), cpu.bp, cpu.sp);
        }
    }
#endif
    return cpu.bp;
}

void fr_leave(const FrameDesc *fd, uint16_t bp)
{
    /* the slots of the register pushes lie below the locals: walk them in push order */
    uint16_t slot = (uint16_t)(bp - (fd->push_ds ? 2u : 0u) - fd->locals);
    uint16_t saved_bp;
    uint32_t i;
    const FrameCtl *ctl = NULL;
    W16_OBS_FORBID("fr_leave");
#if CIV_OBSERVER
    /* the exit probe, before vm_site is restored and before any pop: the return address as
     * fr_enter stored it (0 beyond the control stack's depth) */
    if (g_nprobes != 0u) {
        const VmProbeSlot *p = probe_find(fd->addr);
        if (p != NULL && (p->phases & VM_PROBE_EXIT) != 0u) {
            uint32_t ra = (g_site_depth > 0u && g_site_depth <= VM_SITE_STACK)
                              ? g_ctl_stack[g_site_depth - 1u].ra : 0u;
            probe_call(p, VM_PROBE_EXIT, fd, ra, bp, cpu.sp);
        }
    }
#endif
    if (g_site_depth > 0u) {
        g_site_depth--;
        if (g_site_depth < VM_SITE_STACK) {
            vm_site = g_site_stack[g_site_depth];
            ctl = &g_ctl_stack[g_site_depth];
#if CIV_CHECKED
            g_in_api = ctl->in_api;
#endif
        }
    }
    if (fd->kind == FR_NONE) {
        /* no BP frame: SP-relative (prolog pushes only) */
        slot = (uint16_t)(cpu.sp + 2u * fd->nregs);
    }
    if (ctl != NULL) {
        /* the return address lies above the saved BP word (BP frames) or above the locals */
        uint16_t at = (fd->kind == FR_NONE) ? (uint16_t)(cpu.sp + 2u * fd->nregs + fd->locals)
                                            : (uint16_t)(bp + 2u);
        uint32_t ra = fd->far_ret ? mem_rd32(SS_PTR(at)) : (uint32_t)mem_rd16(SS_PTR(at));
        int smashed = ra != ctl->ra;
        if (fd->kind != FR_NONE) {
            smashed |= mem_rd16(SS_PTR(bp)) != ctl->bp_word;
            if (fd->push_ds) {
                smashed |= mem_rd16(SS_PTR((uint16_t)(bp - 2u))) != ctl->ds;
            }
        }
        if (smashed) {
            /* the original pops the overwritten words and returns through them (FIDELITY F33) */
            vm_fault(VM_FAULT_RETURN, fd->addr,
                     "return through an overwritten saved DS, BP or return address");
        }
    }
    for (i = 0; i < fd->nregs; i++) {
        uint16_t v;
        slot = (uint16_t)(slot - 2u);
        v = mem_rd16(SS_PTR(slot));
        switch (fd->regs[i]) {
        case FRR_SI:
            cpu.si = v;
            break;
        case FRR_DI:
            cpu.di = v;
            break;
        case FRR_DS:
            cpu.ds = v;
            break;
        default:
            break;
        }
    }
    if (fd->kind == FR_NONE) {
        cpu.sp = (uint16_t)(cpu.sp + 2u * fd->nregs + fd->locals);
        cpu.sp = (uint16_t)(cpu.sp + (fd->far_ret ? 4u : 2u) + fd->popbytes);
        return;
    }
    if (fd->popcx) {
        /* pop cx per local word: the last one reads the word just below the saved DS (or BP) */
        cpu.cx = mem_rd16(SS_PTR((uint16_t)(bp - (fd->push_ds ? 2u : 0u) - 2u)));
    }
    if (fd->push_ds) {
        cpu.ds = mem_rd16(SS_PTR((uint16_t)(bp - 2u)));
    }
    saved_bp = mem_rd16(SS_PTR(bp));
    cpu.bp = (fd->kind == FR_BP) ? saved_bp : (uint16_t)(saved_bp - 1u);
    cpu.sp = (uint16_t)(bp + 2u + (fd->far_ret ? 4u : 2u) + fd->popbytes);
}
