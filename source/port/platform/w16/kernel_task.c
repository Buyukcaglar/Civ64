/*
 * kernel_task.c - the task state that KERNEL creates before the task runs, and the KERNEL
 * queries of the run-time start-up (phase 2; DESIGN.md 3.1 "Instance header", "PSP and
 * environment"; prompt 5.5 "Start-up and environment"): the PSP and environment blocks, the
 * instance header, InitTask's results for rt's start-up (which replaces C0W, prompt 5.4), and
 * the APIs GetDOSEnvironment, GetModuleFileName and GetWinFlags.
 *
 * Choices (no Windows 3.1 observation in this project):
 * - The PSP and the environment are the first two dynamic blocks (selectors 0x1428, 0x1430);
 *   Windows allocated both in KERNEL with unknown selectors (masked in comparisons).
 * - The PSP holds INT 20h at 0, the environment selector at 2Ch and an empty command tail
 *   (length 0 at 80h, CR at 81h; the game starts without arguments, WinMain never reads
 *   lpCmdLine).  Everything else is zero.
 * - The default environment is deterministic and has no TZ (prompt 5.5): COMSPEC, PATH and
 *   windir; then the DOS 3 trailer, a word 1 and the module path C:\CIV\CIV.EXE.  Tests inject
 *   another block with w16_task_set_environment.
 * - nCmdShow is SW_SHOWNORMAL (1); WinMain never reads it.
 * - GetWinFlags returns 0x00000429: WF_PMODE | WF_CPU486 | WF_ENHANCED | WF_80x87, a Windows
 *   3.1 enhanced-mode value with WF_PMODE set (prompt 5.5); the high word is 0.  Only the
 *   start-up uses it (g_protectedModeFlag); WinMain's copy is a dead store.
 * - GetModuleFileName copies at most cbFileName - 1 characters and a NUL and returns the
 *   number of characters copied (the start-up passes 0x50, so the path is never cut).
 */
#include <string.h>

#include "dos.h"
#include "kernel_task.h"
#include "vm.h"
#include "w16_api.h"

#define ENV_MAX 0x8000u
#define PSP_SIZE 0x100u
#define TASK_CMDSHOW 1u                               /* SW_SHOWNORMAL */
#define TASK_HINSTANCE (VM_SEL_DGROUP + 2u)           /* 0x1422, the DGROUP handle (DESIGN 3.1) */
#define TASK_STACK_SIZE (VM_STACK_TOP - VM_STACK_BOTTOM)   /* 0x2400, the NE header's stack */
#define WIN_FLAGS 0x00000429u

/* the recorded default: NAME=value strings and the terminating empty string */
static const char k_default_env[] = "COMSPEC=C:\\COMMAND.COM\0PATH=C:\\WINDOWS\0windir=C:\\WINDOWS\0";

static char g_env[ENV_MAX];
static uint32_t g_env_len;      /* 0: the default */
static uint16_t g_env_sel;      /* the environment block, once the task has started */

int w16_task_set_environment(const char *block, uint32_t len)
{
    if (block == NULL) {
        g_env_len = 0u;                                 /* back to the default */
        return 0;
    }
    /* at least one string: the start-up's scan (1000:4316) would run past the terminator of an
     * empty environment (a Windows environment always holds COMSPEC) */
    if (len < 3u || len > ENV_MAX - 0x100u || block[0] == '\0' || block[len - 1u] != '\0' ||
        block[len - 2u] != '\0') {
        return -1;
    }
    memcpy(g_env, block, len);
    g_env_len = len;
    return 0;
}

int w16_task_start(W16TaskStart *out)
{
    const char *env = (g_env_len != 0u) ? g_env : k_default_env;
    uint32_t env_len = (g_env_len != 0u) ? g_env_len : (uint32_t)sizeof k_default_env;
    uint32_t path_len = (uint32_t)strlen(DOS_MODULE_PATH) + 1u;
    uint16_t h;
    uint16_t psp;
    uint16_t envsel;
    uint16_t off;
    psp = vm_block_alloc(PSP_SIZE, 0u, &h);
    if (psp == 0u) {
        return -1;
    }
    envsel = vm_block_alloc(env_len + 2u + path_len, 0u, &h);
    if (envsel == 0u) {
        return -1;
    }
    mem_wr8(VM_PTR(psp, 0x00u), 0xCDu);                 /* INT 20h */
    mem_wr8(VM_PTR(psp, 0x01u), 0x20u);
    mem_wr16(VM_PTR(psp, 0x2Cu), envsel);
    mem_wr8(VM_PTR(psp, 0x80u), 0u);                    /* empty command tail */
    mem_wr8(VM_PTR(psp, 0x81u), 0x0Du);
    mem_write_bytes(VM_PTR(envsel, 0u), env, env_len);
    mem_wr16(VM_PTR(envsel, env_len), 1u);              /* DOS 3 trailer: one string follows */
    mem_write_bytes(VM_PTR(envsel, env_len + 2u), DOS_MODULE_PATH, path_len);
    g_env_sel = envsel;
    for (off = 0u; off < 0x10u; off = (uint16_t)(off + 2u)) {
        mem_wr16(VM_PTR(VM_SEL_DGROUP, off), 0u);
    }
    mem_wr16(VM_PTR(VM_SEL_DGROUP, 0x0Au), VM_STACK_BOTTOM);   /* pStackTop: lowest address */
    mem_wr16(VM_PTR(VM_SEL_DGROUP, 0x0Cu), VM_STACK_TOP);      /* pStackMin: the initial SP */
    mem_wr16(VM_PTR(VM_SEL_DGROUP, 0x0Eu), VM_STACK_TOP);      /* pStackBottom */
    out->ax = 1u;
    out->bx = 0x81u;
    out->cx = (uint16_t)TASK_STACK_SIZE;
    out->dx = TASK_CMDSHOW;
    out->di = TASK_HINSTANCE;
    out->si = 0u;
    out->es = psp;
    return 0;
}

vptr_t w16_GetDOSEnvironment(void)
{
    return (g_env_sel != 0u) ? VM_PTR(g_env_sel, 0u) : 0u;
}

int16_t w16_GetModuleFileName(uint16_t hinst, vptr_t lpszFilename, int16_t cbFileName)
{
    uint32_t n = (uint32_t)strlen(DOS_MODULE_PATH);
    (void)hinst;
    if (cbFileName <= 0) {
        return 0;
    }
    if (n > (uint32_t)(cbFileName - 1)) {
        n = (uint32_t)(cbFileName - 1);
    }
    mem_write_bytes(lpszFilename, DOS_MODULE_PATH, n);
    mem_wr8(fp_add(lpszFilename, n), 0u);
    return (int16_t)n;
}

uint32_t w16_GetWinFlags(void)
{
    return WIN_FLAGS;
}
