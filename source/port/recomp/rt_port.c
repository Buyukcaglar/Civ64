/*
 * rt_port.c - what the recompiled run-time segment (recomp_1000.c) meets outside the program: the start-up
 * imports that civ64 answers itself, INT 1Ah, and faults for the paths civ64 never takes.  Portable C.
 */
#include "recomp_rt.h"
#include "kernel_task.h"

RtWinMainFn rt_winmain = WinMain;

/* a far pascal import: its return address on the stack while it runs, then its arguments popped */
static void import_done(uint32_t ra, uint32_t argbytes)
{
    stk_push32(ra);
    stk_drop((uint16_t)(4u + argbytes));
}

/* KERNEL.InitTask: the registers of a starting task */
void rc_import_KERNEL_91(uint32_t ra)
{
    W16TaskStart ts;
    if (w16_task_start(&ts) != 0) {
        cpu.ax = 0u;                      /* the task's blocks cannot be allocated */
    } else {
        cpu.ax = ts.ax;
        cpu.bx = ts.bx;
        cpu.cx = ts.cx;
        cpu.dx = ts.dx;
        cpu.si = ts.si;
        cpu.di = ts.di;
        cpu.es = ts.es;
    }
    import_done(ra, 0u);
}

/* KERNEL.WaitEvent(task): nothing to wait for */
void rc_import_KERNEL_30(uint32_t ra)
{
    import_done(ra, 2u);
    cpu.ax = 0u;
}

/* USER.InitApp(instance): the message queue exists */
void rc_import_USER_5(uint32_t ra)
{
    import_done(ra, 2u);
    cpu.ax = 1u;
}

/* KERNEL.LoadLibrary("WIN87EM.DLL"): a made-up module; the caller drops the handle */
void rc_import_KERNEL_95(uint32_t ra)
{
    import_done(ra, 4u);
    cpu.ax = 0xFFF8u;
}

/* WIN87EM.__fpMath, service BX: 0 initialise, 2 terminate, 3 set the exception callback */
void rc_import_WIN87EM_1(uint32_t ra)
{
    import_done(ra, 0u);
    if (cpu.bx != 0u && cpu.bx != 2u && cpu.bx != 3u) {
        vm_fault(VM_FAULT_INTERNAL, (uint32_t)cpu.bx, "WIN87EM __fpMath service not emulated");
    }
}

void rc_int(uint32_t n, uint32_t at)
{
    DosRegs r;
    if (n != 0x1Au) {
        vm_fault(VM_FAULT_INTERNAL, at, "software interrupt not emulated");
        return;
    }
    r.ax = cpu.ax;
    r.bx = cpu.bx;
    r.cx = cpu.cx;
    r.dx = cpu.dx;
    r.si = cpu.si;
    r.di = cpu.di;
    r.ds = cpu.ds;
    r.es = cpu.es;
    r.cf = 0u;
    dos_int1a(&r);
    cpu.ax = r.ax;
    cpu.cx = r.cx;
    cpu.dx = r.dx;
}

void rc_check_sp(uint16_t sp, uint32_t fn)
{
    if (cpu.sp != sp) {
        vm_fault(VM_FAULT_INTERNAL, fn, "a run-time routine returned with another stack pointer");
    }
}

void rc_x87(uint32_t fn)
{
    vm_fault(VM_FAULT_INTERNAL, fn, "floating-point path not implemented (rt_fp.c)");
}
