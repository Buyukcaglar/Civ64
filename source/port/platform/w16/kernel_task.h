/*
 * kernel_task.h - the task state that KERNEL creates before the task runs (phase 2; DESIGN.md
 * 3.1 "Instance header", "PSP and environment"), for rt's start-up, which replaces C0W and its
 * InitTask call (prompt 5.4).  Portable C.
 */
#ifndef CIV_KERNEL_TASK_H
#define CIV_KERNEL_TASK_H

#include <stdint.h>

/* InitTask's register results (Windows 3.1 InitTask: AX 1 on success, BX the command-line
 * offset in the PSP, CX the stack size, DX nCmdShow, DI hInstance, SI hPrevInstance, ES the
 * PSP selector) */
typedef struct W16TaskStart {
    uint16_t ax, bx, cx, dx, di, si, es;
} W16TaskStart;

/* The environment block that GetDOSEnvironment returns: `len` bytes of NAME=value strings,
 * each NUL-terminated, ending with an empty string (a second NUL).  Tests inject one before the
 * start-up runs; otherwise the recorded default (no TZ, prompt 5.5) is used; NULL restores the
 * default.  Returns 0, or -1 when the block is malformed, empty (no string) or too long (at
 * most 32,512 bytes). */
int w16_task_set_environment(const char *block, uint32_t len);

/* Creates the PSP and environment blocks (the first two dynamic blocks, selectors 0x1428 and
 * 0x1430 on a fresh VM), writes the instance header 1420:0000..000F and returns InitTask's
 * results.  Returns 0, or -1 when an allocation fails. */
int w16_task_start(W16TaskStart *out);

#endif /* CIV_KERNEL_TASK_H */
