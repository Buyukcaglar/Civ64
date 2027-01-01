/*
 * rt_int.h - internal helpers of the run-time layer (portable C).
 *
 * rt functions follow the listing of segment 1000 instruction group by instruction group: the
 * same frame (fr_enter/fr_leave with the generated descriptor), the same extra pushes and pops
 * inside the body, the same memory accesses in the same order and width (string instructions
 * are emulated element by element with the helpers below), the same values in SI/DI where a
 * nested call saves them, and the result left in the emulated AX/DX (DESIGN.md section 4).
 * Arguments are read from their stack slots, as the listing does; the checked build verifies
 * that the slots hold the C arguments (which catches push errors of the callers).
 */
#ifndef RT_INT_H
#define RT_INT_H

#include "civ_frames.h"
#include "dos.h"
#include "rt_api.h"
#include "vm.h"

/* The task's WinMain, called by the task entry (1000:00A7 `call far WinMain`): the translated
 * game's (core, seg002_1008_s), or the phase-2 stub core of the headless harness
 * (tests/headless/stub_core.c, `--core stub`), which sets it before the run. */
typedef int16_t (*RtWinMainFn)(uint32_t ra, uint16_t hInstance, uint16_t hPrevInstance,
                               vptr_t lpCmdLine, int16_t nCmdShow);
extern RtWinMainFn rt_winmain;

/* return address of a call inside segment 1000 (`push cs; call near` or `call far`) */
#define RA_1000(off) (0x10000000u | (uint32_t)(off))

/* argument slots of the current frame */
static inline uint16_t rt_arg16(uint16_t bp, uint16_t off)
{
    return mem_rd16(FR_PTR(bp, off));
}

static inline uint32_t rt_arg32(uint16_t bp, uint16_t off)
{
    return mem_rd32(FR_PTR(bp, off));
}

/* Checked build: the stack slot [bp+off] of `width` bytes must hold the C argument `value`
 * (a char argument is checked in its low byte only: callers push AX with whatever AH holds). */
void rt_check_arg(uint16_t bp, uint16_t off, uint32_t value, uint16_t width, const char *what);
#if CIV_CHECKED
#define RT_CHK8(bp, off, v, what) rt_check_arg((bp), (off), (uint32_t)(uint8_t)(v), 1u, (what))
#define RT_CHK16(bp, off, v, what) rt_check_arg((bp), (off), (uint32_t)(uint16_t)(v), 2u, (what))
#define RT_CHK32(bp, off, v, what) rt_check_arg((bp), (off), (uint32_t)(v), 4u, (what))
#else
#define RT_CHK8(bp, off, v, what) ((void)(v))
#define RT_CHK16(bp, off, v, what) ((void)(v))
#define RT_CHK32(bp, off, v, what) ((void)(v))
#endif

/* Checked build: a register argument (for example DX:AX) must hold the C argument `v` */
#if CIV_CHECKED
#define RT_CHKREG(reg, v, what)                                                                \
    do {                                                                                       \
        if ((uint32_t)(reg) != (uint32_t)(v)) {                                                \
            vm_fault(VM_FAULT_INTERNAL, (uint32_t)(reg), (what));                              \
        }                                                                                      \
    } while (0)
#else
#define RT_CHKREG(reg, v, what) ((void)(v))
#endif

/* `int 21h` with the emulated registers (AX..DI, ES) and `ds`, the listing's DS at the
 * instruction (rt never changes cpu.ds: an `lds dx,[...]` passes the loaded selector here).
 * The virtual DOS writes its results back into the emulated registers; returns CF. */
static inline int rt_int21(uint16_t ds)
{
    DosRegs r;
    r.ax = cpu.ax;
    r.bx = cpu.bx;
    r.cx = cpu.cx;
    r.dx = cpu.dx;
    r.si = cpu.si;
    r.di = cpu.di;
    r.ds = ds;
    r.es = cpu.es;
    r.cf = 0u;
    dos_int21(&r);
    cpu.ax = r.ax;
    cpu.bx = r.bx;
    cpu.cx = r.cx;
    cpu.dx = r.dx;
    cpu.si = r.si;
    cpu.di = r.di;
    cpu.es = r.es;
    return r.cf != 0u;
}

/* AH := v, AL kept (`mov ah,v`) */
static inline void rt_set_ah(uint8_t v)
{
    cpu.ax = (uint16_t)((cpu.ax & 0x00FFu) | ((uint16_t)v << 8));
}

/* AL := v, AH kept (`mov al,v`) */
static inline void rt_set_al(uint8_t v)
{
    cpu.ax = (uint16_t)((cpu.ax & 0xFF00u) | v);
}

/* DL := v, DH kept (`mov dl,v`) */
static inline void rt_set_dl(uint8_t v)
{
    cpu.dx = (uint16_t)((cpu.dx & 0xFF00u) | v);
}

/* cwd: DX := sign of AX */
static inline void rt_cwd(void)
{
    cpu.dx = (cpu.ax & 0x8000u) ? 0xFFFFu : 0u;
}

/* cbw: AX := sign-extended AL */
static inline void rt_cbw(void)
{
    cpu.ax = (uint16_t)vm_s8(cpu.ax);
}

/* sar r16,n (0 <= n < 16) without implementation-defined signed shifts */
static inline uint16_t rt_sar16(uint16_t v, unsigned n)
{
    uint16_t r = (uint16_t)(v >> n);
    if ((v & 0x8000u) != 0u && n != 0u) {
        r = (uint16_t)(r | (uint16_t)(0xFFFFu << (16u - n)));
    }
    return r;
}

/* `les reg,[mem]`: one dword read of a far pointer; ES := its selector, returns its offset */
static inline uint16_t rt_les(vptr_t p)
{
    uint32_t v = mem_rd32(p);
    cpu.es = (uint16_t)(v >> 16);
    return (uint16_t)(v & 0xFFFFu);
}

/* DGROUP:(table + bx) with 16-bit offset arithmetic, as `[bx+table]` addresses it */
static inline vptr_t rt_ds_at(uint32_t table_va, uint16_t bx)
{
    return VM_PTR(VM_SEL_DGROUP, (uint16_t)((uint32_t)VM_OFF(table_va) + bx));
}

/* `push ss; lea ax,[bp+disp]; push ax`: pushes the far pointer to a stack local, returns it */
static inline vptr_t rt_push_local(uint16_t bp, int16_t disp)
{
    stk_push16((uint16_t)VM_SEL_DGROUP);
    cpu.ax = (uint16_t)(bp + (uint16_t)disp);
    stk_push16(cpu.ax);
    return VM_PTR(VM_SEL_DGROUP, cpu.ax);
}

/* `add [lo],a; adc [lo+2],d` on a 32-bit memory pair */
static inline void rt_add32_mem(vptr_t lo, uint16_t a, uint16_t d)
{
    uint32_t s = (uint32_t)mem_rd16(lo) + a;
    vptr_t hi = fp_add(lo, 2u);
    mem_wr16(lo, (uint16_t)s);
    mem_wr16(hi, (uint16_t)(mem_rd16(hi) + d + (s >> 16)));
}

/* `push ax; call __IOerror` at a call site whose next instruction is `ret_ip` */
static inline void rt_io_error_ax(uint16_t ret_ip)
{
    uint16_t code = cpu.ax;
    stk_push16(code);
    (void)rt___IOerror(RA_1000(ret_ip), vm_s16(code));
}

/* results in the emulated registers */
static inline void rt_ret16(uint16_t v)
{
    cpu.ax = v;
}

static inline void rt_ret32(uint32_t v)
{
    cpu.ax = (uint16_t)(v & 0xFFFFu);
    cpu.dx = (uint16_t)(v >> 16);
}

/* ---- string instructions -------------------------------------------------------------------
 * The pointers are the ES:DI / DS:SI pairs; only the 16-bit offsets move (wrapping within the
 * segment); every element access goes through the accessors (limit faults).  A repeated
 * instruction with CX = 0 executes no iteration and leaves ZF unchanged: the caller passes the
 * ZF that the preceding flag-setting instruction produced. */

/* repne scasb with AL = al: ZF after the last comparison */
static inline int rt_repne_scasb(vptr_t *di, uint16_t *cx, uint8_t al, int zf)
{
    while (*cx != 0u) {
        uint8_t b = mem_rd8(*di);
        *di = fp_add(*di, 1u);
        *cx = (uint16_t)(*cx - 1u);
        zf = (b == al);
        if (zf) {
            break;
        }
    }
    return zf;
}

/* repe cmpsb: [si] against es:[di]; ZF after the last comparison */
static inline int rt_repe_cmpsb(vptr_t *si, vptr_t *di, uint16_t *cx, int zf)
{
    while (*cx != 0u) {
        uint8_t a = mem_rd8(*si);
        uint8_t b = mem_rd8(*di);
        *si = fp_add(*si, 1u);
        *di = fp_add(*di, 1u);
        *cx = (uint16_t)(*cx - 1u);
        zf = (a == b);
        if (!zf) {
            break;
        }
    }
    return zf;
}

/* rep movsb / rep movsw / rep stosb / rep stosw, direction flag clear */
static inline void rt_rep_movsb(vptr_t *si, vptr_t *di, uint16_t *cx)
{
    while (*cx != 0u) {
        mem_wr8(*di, mem_rd8(*si));
        *si = fp_add(*si, 1u);
        *di = fp_add(*di, 1u);
        *cx = (uint16_t)(*cx - 1u);
    }
}

static inline void rt_rep_movsw(vptr_t *si, vptr_t *di, uint16_t *cx)
{
    while (*cx != 0u) {
        mem_wr16(*di, mem_rd16(*si));
        *si = fp_add(*si, 2u);
        *di = fp_add(*di, 2u);
        *cx = (uint16_t)(*cx - 1u);
    }
}

static inline void rt_rep_stosb(vptr_t *di, uint16_t *cx, uint8_t al)
{
    while (*cx != 0u) {
        mem_wr8(*di, al);
        *di = fp_add(*di, 1u);
        *cx = (uint16_t)(*cx - 1u);
    }
}

static inline void rt_rep_stosw(vptr_t *di, uint16_t *cx, uint16_t ax)
{
    while (*cx != 0u) {
        mem_wr16(*di, ax);
        *di = fp_add(*di, 2u);
        *cx = (uint16_t)(*cx - 1u);
    }
}

/* single movsb / movsw honouring the direction flag (df = 1: backwards) */
static inline void rt_movsb_df(vptr_t *si, vptr_t *di, int df)
{
    mem_wr8(*di, mem_rd8(*si));
    *si = fp_add(*si, df ? 0xFFFFu : 1u);
    *di = fp_add(*di, df ? 0xFFFFu : 1u);
}

static inline void rt_rep_movsw_df(vptr_t *si, vptr_t *di, uint16_t *cx, int df)
{
    while (*cx != 0u) {
        mem_wr16(*di, mem_rd16(*si));
        *si = fp_add(*si, df ? 0xFFFEu : 2u);
        *di = fp_add(*di, df ? 0xFFFEu : 2u);
        *cx = (uint16_t)(*cx - 1u);
    }
}

#endif /* RT_INT_H */
