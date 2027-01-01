/*
 * vm.h - emulated 16-bit memory of the civ64 port: selectors and images, virtual far pointers,
 * the emulated registers and stack, function frames, and the fault policy.
 *
 * Portable C (common subset of C99 and C11/C17); see claude/port/docs/DESIGN.md section 3.
 * A virtual far pointer is (selector << 16) | offset.  Every byte of emulated memory is read and
 * written through mem_rd* / mem_wr*, which check the selector limit (386 protected mode: a
 * multi-byte access must fit below the limit as a whole).
 */
#ifndef CIV_VM_H
#define CIV_VM_H

#include <stddef.h>
#include <stdint.h>

/* The extension's observer (claude/docs/x64-port-scaling-dos-prompt.md 5.2; DESIGN.md 12.5): 1 by
 * default; `build.cmd checked noobs` defines 0, which removes the events, the probe table and its
 * hooks, the presentation tick and the guard (ext-d1-draft-A.md 9). */
#ifndef CIV_OBSERVER
#define CIV_OBSERVER 1
#endif

typedef uint32_t vptr_t;

#define VM_SEL(p) ((uint16_t)(((uint32_t)(p)) >> 16))
#define VM_OFF(p) ((uint16_t)(((uint32_t)(p)) & 0xFFFFu))
#define VM_PTR(sel, off) ((((uint32_t)(uint16_t)(sel)) << 16) | (((uint32_t)(off)) & 0xFFFFu))

/* selector layout (DESIGN 3.1) */
#define VM_SEL_CODE_FIRST 0x1000u
#define VM_SEL_CODE_LAST 0x1220u
#define VM_SEL_DATA_FIRST 0x1228u
#define VM_SEL_DGROUP 0x1420u
#define VM_SEL_DYN_FIRST 0x1428u
#define VM_SEL_DYN_END 0x7FF8u   /* dynamic runs end below the platform scratch selector */
#define VM_SEL_SCRATCH 0x7FF8u
#define VM_SEL_DYN_LIMIT 0x8000u
#define VM_NSEL (VM_SEL_DYN_LIMIT / 8u)
#define VM_AHINCR 8u
#define VM_AHSHIFT 3u
#define VM_GRANULE 32u /* platform fact (inferred): Win 3.1 global arena granularity */

/* DGROUP layout (DESIGN 3.1): data 0..0xB4BD, stack 0xB4BE..0xD8BD, local heap ..0xE4BD */
#define VM_DGROUP_IMAGE 0xB4BEu
#define VM_STACK_BOTTOM 0xB4BEu
#define VM_STACK_TOP 0xD8BEu
#define VM_DGROUP_SIZE 0xE4BEu

enum VmSegKind {
    VM_SEG_FREE = 0,      /* never allocated */
    VM_SEG_CODE = 1,      /* code segment: no image, data access faults */
    VM_SEG_DATA = 2,      /* NE data segment (incl. DGROUP) */
    VM_SEG_BLOCK = 3,     /* GlobalAlloc block tile */
    VM_SEG_FREED = 4,     /* released block tile, quarantined until reused: access faults */
    VM_SEG_SCRATCH = 5    /* platform-owned scratch (structures passed to callbacks) */
};

typedef struct VmSeg {
    uint8_t *base;        /* host bytes of this tile (limit + 1 bytes) */
    uint32_t limit;       /* last valid offset (<= 0xFFFF) */
    uint16_t kind;        /* enum VmSegKind */
    uint16_t handle;      /* global handle of the owning block (0 for NE segments) */
    uint16_t first_sel;   /* first selector of the owning block */
    uint16_t ntiles;      /* tiles of the owning block */
    uint32_t block_size;  /* requested size of the owning block (GlobalAlloc) */
    uint32_t alloc_id;    /* deterministic allocation number (0 for NE segments) */
    uint16_t lock_count;
    uint16_t flags;       /* GlobalAlloc flags */
    uint32_t freed_at;    /* VM_SEG_FREED: release number of the block (vm_block_free count) */
} VmSeg;

/* ---- fault policy (DESIGN 3.3) ---------------------------------------------------------- */
enum VmFaultKind {
    VM_FAULT_LIMIT = 1,   /* offset beyond the selector limit */
    VM_FAULT_NULLSEL = 2, /* selector 0 */
    VM_FAULT_BADSEL = 3,  /* never allocated / freed / not a data selector */
    VM_FAULT_CODESEL = 4, /* data access through a code selector */
    VM_FAULT_DIVIDE = 5,  /* divide error (zero divisor or quotient overflow) */
    VM_FAULT_CALL = 6,    /* call through a value that is not a known code pointer */
    VM_FAULT_STACK = 7,   /* emulated stack overflow (SP below the stack area) */
    VM_FAULT_INTERNAL = 8, /* port-internal inconsistency */
    VM_FAULT_RETURN = 9   /* return through an overwritten saved DS, BP or return address
                             (a general protection fault in the original; FIDELITY F33) */
};

/* Called on a fault.  vm_fault never returns (review finding m6): it calls the installed
 * handler (which may show the fault) and then host_fault, which ends the process or unwinds the
 * headless harness (longjmp).  Code after a vm_fault call is unreachable; it stays memory-safe
 * anyway. */
typedef void (*VmFaultHandler)(int kind, uint32_t address, uint32_t site, const char *what);
void vm_set_fault_handler(VmFaultHandler h);
void vm_fault(int kind, uint32_t address, const char *what);

/* current site for diagnostics: the original SSSS:OOOO statement marker being executed.
 * fr_enter saves the caller's site and fr_leave restores it, so a record made after a call
 * returns names the caller's statement (review finding m4). */
extern uint32_t vm_site;
/* Tests (test_start): fr_enter of the function at this SSSS:OOOO faults with VM_FAULT_INTERNAL
 * at that address before it writes anything, so the caller's arguments stay on the emulated
 * stack exactly as at the original call (what an unported function's stub leaves); 0: off. */
extern uint32_t vm_stop_entry;
/* Step counting for the harness's watchdog and checkpoints (DESIGN.md 9; checked build only):
 * every statement marker and every API call counts one step, and the installed step function
 * (NULL: none) sees each one, with the marker's site or VM_STEP_API.  The step function may
 * stop the run (it longjmps back into the harness, like a fault).  The other builds count the
 * statement markers only (no step function, no API steps): host_sync.c's spin test. */
#define VM_STEP_API 0u
extern uint64_t vm_steps;               /* markers and API calls since vm_init */
typedef void (*VmStepFn)(uint32_t site);
void vm_set_step_fn(VmStepFn fn);
void vm_step(uint32_t site);
#if CIV_CHECKED
#define VM_SITE(a) vm_step((uint32_t)(a))
#define VM_API_STEP() vm_step(VM_STEP_API)
#define VM_API_ENTER() vm_api_enter()
#define VM_API_LEAVE() vm_api_leave()
#else
#define VM_SITE(a) (vm_site = (uint32_t)(a), (void)++vm_steps)
#define VM_API_STEP() ((void)0)
#define VM_API_ENTER() ((void)0)
#define VM_API_LEAVE() ((void)0)
#endif

/* Checked build: the last writer of every DGROUP byte, for the rule 6.6 class (a) headless tests
 * (harness --probe, tests/harness/uninit.py).  A write is attributed to
 *   VM_WR_CODE      a ported statement (site = vm_site),
 *   VM_WR_PROLOG    fr_enter's frame words (site = the entered function's SSSS:OOOO),
 *   VM_WR_PLATFORM  platform code inside an API call: between the generated adapter's
 *                   VM_API_ENTER (after it pushes the return address) and VM_API_LEAVE, outside
 *                   the frames of ported procedures it calls back (site = vm_site).
 * Every VM_API_ENTER also records the emulated SP: the unmodelled frames of USER/GDI/KERNEL code
 * (5.2 item 7 "Not modelled") may have overwritten any byte below it, so `api_after` reports an
 * API call made after the byte's last write with its SP above the byte. */
enum VmWriterKind { VM_WR_NONE = 0, VM_WR_CODE = 1, VM_WR_PROLOG = 2, VM_WR_PLATFORM = 3 };
typedef struct VmWriteInfo {
    uint64_t steps;     /* vm_steps at the write (0 with VM_WR_NONE: never written) */
    uint32_t site;
    uint8_t kind;       /* enum VmWriterKind */
    uint8_t api_after;  /* 1: an API call since the write had its SP above this byte */
    /* with api_after: of those API calls, the one whose SP lies closest above the byte (the
     * smallest unmodelled frame depth that reaches it), from a log of the latest calls */
    uint16_t api_dist;  /* its SP minus the byte's offset */
    uint32_t api_site;  /* the statement marker that called it */
    uint32_t api_calls; /* the API calls since the write with their SP above the byte */
    uint8_t api_exact;  /* 0: the log no longer holds every call since the write */
} VmWriteInfo;
#if CIV_CHECKED
void vm_api_enter(void);
void vm_api_leave(void);
void vm_last_write(uint16_t off, VmWriteInfo *out);    /* the DGROUP byte at 1420:off */
uint64_t vm_frame_steps(void);  /* vm_steps at the innermost ported frame's fr_enter (0: none) */
#endif

/* Checked build (5.2 item 3, review finding M3): an access of `width` bytes at `a` made through
 * the object [obj, obj + size) that leaves the object, and an index `i` outside its dimension of
 * `n` elements, are recorded with the current site; the access itself proceeds unchanged (only
 * the selector limit faults).  The harness triages the records against the allowlist. */
enum VmOobWhat {
    VM_OOB_EXTENT = 0,  /* the access leaves the object */
    VM_OOB_INDEX1 = 1,  /* first index outside its dimension */
    VM_OOB_INDEX2 = 2,  /* second index outside its dimension */
    VM_OOB_MEMBER = 3,  /* member-array index outside the member (obj = member offset for a
                           pointer access) */
    VM_OOB_INDEX3 = 4   /* third index outside its dimension (acc_ix3) */
};
typedef struct VmOobHit {
    uint32_t site;      /* vm_site at the first hit */
    uint32_t addr;      /* first computed address */
    uint32_t obj;       /* object base */
    uint32_t what;      /* enum VmOobWhat */
    uint32_t index;     /* first offending index (VM_OOB_INDEX1/2/3, VM_OOB_MEMBER) */
    uint32_t count;     /* number of hits at this (site, object, what) */
} VmOobHit;
#define VM_OOB_MAX 1024u
extern VmOobHit vm_oob_hits[VM_OOB_MAX];
extern uint32_t vm_oob_count;       /* distinct (site, object, what) records */
extern uint32_t vm_oob_lost;        /* records that did not fit */
uint32_t acc_chk(uint32_t a, uint32_t obj, uint32_t size, uint32_t width);
void acc_chk_index(uint32_t a, uint32_t obj, uint32_t i, uint32_t n, uint32_t what);

/* ---- segments ------------------------------------------------------------------------------ */
extern VmSeg vm_segs[VM_NSEL];

void vm_init(void);                 /* forget everything (frees host memory) */
void vm_shutdown(void);
/* define a segment loaded from the NE file; image may be NULL for code */
int vm_define_segment(uint16_t sel, int kind, const uint8_t *image, uint32_t image_len,
                      uint32_t alloc_size);
VmSeg *vm_seg(uint16_t sel);        /* NULL if out of range */
/* VERR: 1 if `sel` names a readable segment (data, block, scratch, or code: Win16 code segments
 * are execute/read, platform fact (inferred)); 0 for selector 0, freed or never-allocated
 * selectors.  The program's only use is ioctl's buffer check (1000:427B). */
int vm_verr(uint16_t sel);
uint32_t vm_round_limit(uint32_t size); /* size -> selector limit (granularity) */

/* Global blocks (KERNEL emulation uses these; DESIGN 3.1).  Selector policy (review finding
 * B2): a block of k tiles takes the next k never-used selectors while they last; after that
 * it takes the k consecutive released selectors whose latest release is the oldest (lowest
 * first selector on a tie), so a released selector is reused as late as possible and a stale
 * pointer faults until then.  No run available: 0 (the allocation fails).  Releasing a block
 * frees its host memory at once. */
uint16_t vm_block_alloc(uint32_t size, uint16_t flags, uint16_t *out_handle);
int vm_block_free(uint16_t sel);
uint32_t vm_block_frees(void);      /* blocks released so far */
uint16_t vm_handle_to_sel(uint16_t handle);
uint16_t vm_sel_to_handle(uint16_t sel);

/* ---- byte access ----------------------------------------------------------------------------- */
uint8_t mem_rd8(vptr_t p);
uint16_t mem_rd16(vptr_t p);
uint32_t mem_rd32(vptr_t p);
void mem_wr8(vptr_t p, uint8_t v);
void mem_wr16(vptr_t p, uint16_t v);
void mem_wr32(vptr_t p, uint32_t v);
/* host pointer to n bytes at p (n >= 1) after a limit check; for bulk copies in rt/w16 only */
uint8_t *mem_host(vptr_t p, uint32_t n);
/* MODERN-37: the host bytes of the n bytes at p (n >= 1) when mem_rd8 of each of them, in one selector, reads them
 * without a fault, else NULL (the caller reads them byte by byte, faults included); for w16's bulk reads only */
const uint8_t *mem_span_rd(vptr_t p, uint32_t n);
/* byte by byte, ascending.  Not SCOPY@: __StructCopy (1000:137F) copies words, then a final
 * byte, which differs on overlapping ranges; rt___StructCopy follows its own listing. */
void mem_copy(vptr_t dst, vptr_t src, uint32_t n);
void mem_fill(vptr_t dst, uint8_t v, uint32_t n);
void mem_read_bytes(vptr_t src, void *dst, uint32_t n);
void mem_write_bytes(vptr_t dst, const void *src, uint32_t n);

/* MODERN-37: vm.c's checked access (vm_resolve: the faults, and a Checked build's write bookkeeping) */
uint8_t *vm_access(vptr_t p, uint32_t n, int write);
/* MODERN-37: in a Release build (no write bookkeeping) the accessors' path for an access that cannot fault (a data,
 * block or scratch selector and an offset within its limit, vm.c vm_at) is inline at every call site: the same
 * checks in the same order, the same bytes; every other access goes through vm_access as before.  A core function's
 * byte loop (OverlayTile, ReplaceTileColor: one call a pixel) then makes no calls.  vm.c defines the functions
 * themselves (VM_ACCESS_FUNCTIONS); Checked builds call them. */
#if !CIV_CHECKED && !defined(VM_ACCESS_FUNCTIONS)
static inline uint8_t *vm_at_inline(vptr_t p, uint32_t n, int write)
{
    uint16_t sel = VM_SEL(p);
    uint16_t off = VM_OFF(p);
    if (sel != 0u && (sel & 7u) == 0u && sel < VM_SEL_DYN_LIMIT) {
        const VmSeg *s = &vm_segs[sel >> 3];
        if (s->kind != VM_SEG_FREE && s->kind != VM_SEG_FREED && s->kind != VM_SEG_CODE &&
            (uint32_t)off + n - 1u <= s->limit) {
            return s->base + off;
        }
    }
    return vm_access(p, n, write);
}
static inline uint8_t vm_rd8_inline(vptr_t p)
{
    return *vm_at_inline(p, 1u, 0);
}
static inline uint16_t vm_rd16_inline(vptr_t p)
{
    const uint8_t *b = vm_at_inline(p, 2u, 0);
    return (uint16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
}
static inline uint32_t vm_rd32_inline(vptr_t p)
{
    const uint8_t *b = vm_at_inline(p, 4u, 0);
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static inline void vm_wr8_inline(vptr_t p, uint8_t v)
{
    *vm_at_inline(p, 1u, 1) = v;
}
static inline void vm_wr16_inline(vptr_t p, uint16_t v)
{
    uint8_t *b = vm_at_inline(p, 2u, 1);
    b[0] = (uint8_t)(v & 0xFFu);
    b[1] = (uint8_t)(v >> 8);
}
static inline void vm_wr32_inline(vptr_t p, uint32_t v)
{
    uint8_t *b = vm_at_inline(p, 4u, 1);
    b[0] = (uint8_t)(v & 0xFFu);
    b[1] = (uint8_t)((v >> 8) & 0xFFu);
    b[2] = (uint8_t)((v >> 16) & 0xFFu);
    b[3] = (uint8_t)(v >> 24);
}
#define mem_rd8(p) vm_rd8_inline(p)
#define mem_rd16(p) vm_rd16_inline(p)
#define mem_rd32(p) vm_rd32_inline(p)
#define mem_wr8(p, v) vm_wr8_inline((p), (v))
#define mem_wr16(p, v) vm_wr16_inline((p), (v))
#define mem_wr32(p, v) vm_wr32_inline((p), (v))
#endif

/* signed views */
#define mem_rds8(p) ((int8_t)vm_s8(mem_rd8(p)))
#define mem_rds16(p) (vm_s16(mem_rd16(p)))
#define mem_rds32(p) (vm_s32(mem_rd32(p)))

/* ---- wrap helpers (rule 6.2): defined conversions, no implementation-defined casts ---------- */
static inline int8_t vm_s8(uint32_t x)
{
    uint32_t u = x & 0xFFu;
    return (int8_t)(u < 0x80u ? (int32_t)u : (int32_t)u - 0x100);
}
static inline int16_t vm_s16(uint32_t x)
{
    uint32_t u = x & 0xFFFFu;
    return (int16_t)(u < 0x8000u ? (int32_t)u : (int32_t)u - 0x10000);
}
static inline int32_t vm_s32(uint32_t u)
{
    return (u < 0x80000000u) ? (int32_t)u : -(int32_t)(0xFFFFFFFFu - u) - 1;
}

/* ---- far / huge pointer arithmetic (5.2 item 4) ---------------------------------------------- */
/* far: only the 16-bit offset changes, mod 0x10000 (a function: each argument evaluated once) */
static inline vptr_t fp_add(vptr_t p, uint32_t delta)
{
    return VM_PTR(VM_SEL(p), (uint32_t)VM_OFF(p) + delta);
}
vptr_t hp_add(vptr_t p, int32_t delta);   /* huge: carry into the selector by AHINCR per 64 KB */
int32_t hp_sub(vptr_t a, vptr_t b);       /* linear(a) - linear(b), linear = (sel >> AHSHIFT) << 16 | off */
int hp_cmp(vptr_t a, vptr_t b);           /* unsigned 32-bit selector:offset compare */

/* ---- emulated registers ---------------------------------------------------------------------- */
typedef struct VmCpu {
    uint16_t sp, bp, si, di, ds;
    uint16_t ax, bx, cx, dx;            /* only where rule 6.6 class (c) needs them */
    uint16_t es;                        /* loaded by rt where its listing loads ES; written by
                                           rt's `push es` (an approximation of the original ES
                                           where core code loaded it last, DESIGN.md 3.4 "ES") */
    uint16_t sp_min;                    /* lowest SP seen (acceptance records) */
} VmCpu;
extern VmCpu cpu;

#define REG_SI_I16 (*(int16_t *)&cpu.si)
#define REG_SI_U16 (cpu.si)
#define REG_DI_I16 (*(int16_t *)&cpu.di)
#define REG_DI_U16 (cpu.di)

/* A far pointer that the original holds in DS:SI or ES:DI (the recovered C's declaration comment
   `ds:si` / `es:di`): the port keeps the C variable and mirrors its offset into the emulated
   register at every assignment, so callee frames save the original's SI/DI word (DESIGN.md 3.4
   "Register variables"). */
static inline vptr_t vm_shadow_si(vptr_t p)
{
    cpu.si = VM_OFF(p);
    return p;
}
static inline vptr_t vm_shadow_di(vptr_t p)
{
    cpu.di = VM_OFF(p);
    return p;
}

void stk_push16(uint16_t v);
void stk_push32(uint32_t v);          /* high word first: low word ends at the lower address */
uint16_t stk_pop16(void);
void stk_drop(uint16_t nbytes);       /* SP += n (caller's add sp,n) */
void stk_reserve(uint16_t nbytes);    /* SP -= n (sub sp,n) with the overflow check */
#define SS_PTR(off) VM_PTR(VM_SEL_DGROUP, (off))

/* ---- function frames (DESIGN 3.4) ------------------------------------------------------------ */
enum FrameKind {
    FR_NONE = 0,          /* no BP frame */
    FR_WIN_FAR = 1,       /* mov ax,ds; nop; inc bp; push bp; mov bp,sp; push ds; mov ds,ax */
    FR_FAR_BP = 2,        /* inc bp; push bp; mov bp,sp */
    FR_BP = 3,            /* push bp; mov bp,sp (near or far) */
    FR_JUMP = 4           /* tail-jump stub (`jmp target`): no frame of its own; its port
                             function calls the target with the caller's return address,
                             and fr_enter faults if it is ever entered */
};
enum FrameReg { FRR_SI = 1, FRR_DI = 2, FRR_DS = 3 };

typedef struct FrameDesc {
    uint32_t addr;        /* SSSS:OOOO of the function */
    const char *name;
    uint16_t argbytes;    /* argument bytes the caller pushes (0 for register arguments) */
    uint16_t popbytes;    /* bytes the return pops besides the return address (retf N) */
    uint8_t kind;         /* enum FrameKind */
    uint8_t far_ret;      /* 1: 4-byte return address (far or push cs + near call), 0: 2 bytes */
    uint8_t push_ds;      /* push ds right after mov bp,sp */
    uint8_t nregs;        /* pushes after sub sp,N (enum FrameReg), in push order */
    uint8_t regs[4];
    uint16_t locals;      /* sub sp,N */
    uint8_t popcx;        /* 1: every epilogue discards the locals with `pop cx` (one per word),
                             which leaves the word at [bp - 2*push_ds - 2] in CX (fr_leave sets
                             cpu.cx); 0: `lea sp,[bp-2]` / `mov sp,bp` or no locals */
} FrameDesc;

/* Write the return address and the prolog pushes; the caller of fr_enter has already written
 * the argument words with stk_push16/stk_push32.  Returns the new BP.  The checked build also
 * records the function for the coverage report (host_coverage, at vm_shutdown). */
uint16_t fr_enter(const FrameDesc *fd, uint32_t ra);
/* The coverage record of an entry that has no frame of its own (register helpers, entry
 * aliases, jumps through a vector): checked build only. */
#if CIV_CHECKED
void vm_cover(const FrameDesc *fd);
#define VM_COVER(fd) vm_cover(fd)
#else
#define VM_COVER(fd) ((void)0)
#endif
/* Epilogue: restore the saved registers from their slots (as pop does), CX for `pop cx`
 * teardowns, and pop the return address and popbytes argument bytes (retf N).  A cdecl caller
 * then drops its own arguments with stk_drop where the listing adjusts SP (add sp,n / pop cx),
 * DESIGN.md 3.4.  Body pushes (pushes that are not frame saves, review finding B1) are not part
 * of the descriptor: the function pushes and pops them itself. */
void fr_leave(const FrameDesc *fd, uint16_t bp);

#if CIV_OBSERVER
/* The observer's probes (extension O2; ext-d1-draft-A.md 4.1, 4.2).  A probe fires in fr_enter
 * after the frame is complete (VM_PROBE_ENTER: the arguments are framed) and as the first statement
 * of fr_leave (VM_PROBE_EXIT: AX and DX as the function left them where the translator writes
 * them).  `ra` is the return address as fr_enter stored it: the full SSSS:OOOO for a far return,
 * the offset only for a near one.  The hook counts nothing and records nothing: vm_steps, vm_site,
 * the checked records and the emulated memory are untouched, and the probe function runs inside
 * the observer's guard (w16_obs.h).  The table is keyed by FrameDesc.addr. */
enum { VM_PROBE_ENTER = 1, VM_PROBE_EXIT = 2 };
#define VM_PROBE_MAX 256u
typedef void (*VmProbeFn)(uint16_t id, uint8_t phase, const FrameDesc *fd, uint32_t ra, uint16_t bp,
                          uint16_t sp);
/* Clears the table, then enters addr[i] with id i and phases[i] (VM_PROBE_* bits) for i < n, all
 * calling fn.  0; -1 (and an empty table) for more than VM_PROBE_MAX entries, an address 0, a
 * duplicate address or a NULL fn with n > 0.  n 0 removes every probe. */
int vm_probe_install(const uint32_t *addr, const uint8_t *phases, uint32_t n, VmProbeFn fn);
/* the installed entries (tests and the harness's observer-probes.log) */
uint32_t vm_probe_count(void);
#if CIV_CHECKED
/* the Checked guard's sentinel (w16_obs.c): every emulated write since vm_init, and every handle
 * and selector allocation (vm_block_alloc, handles.c hpool_alloc) */
extern uint64_t vm_obs_writes;
extern uint64_t vm_obs_allocs;
#endif
#endif

/* stack-resident locals and arguments: 0x1420:(bp+disp) */
#define FR_PTR(bp, disp) VM_PTR(VM_SEL_DGROUP, (uint32_t)(bp) + (uint32_t)(disp))

/* data strings in DGROUP (rule 6.13) */
#define DSTR(off) VM_PTR(VM_SEL_DGROUP, (off))

#endif /* CIV_VM_H */
