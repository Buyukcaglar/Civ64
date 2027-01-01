/*
 * pdos_x86.h - a bounded 8086 real-mode interpreter for the DOS sound drivers (OPT-AUDIO-IBM-02;
 * docs/dos-audio-ibm-record.md 6).  It runs a driver's own code unmodified: 1 MiB of memory (the 20-bit
 * address wraps, A20 off), the 8086 integer instructions with the 80186 additions (PUSH immediate, PUSHA/POPA,
 * IMUL by immediate, shifts by immediate, ENTER/LEAVE), port and interrupt hooks, and an instruction budget.
 * No floating point (ESC is skipped), no protected mode, no prefetch or timing model.  A far call ends at a
 * sentinel return address.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_X86_H
#define PDOS_X86_H

#include <stdint.h>

#define PDOS_X86_MEM 0x100000u       /* 1 MiB */

/* registers: r[] in the 8086 encoding order */
enum { PDOS_AX, PDOS_CX, PDOS_DX, PDOS_BX, PDOS_SP, PDOS_BP, PDOS_SI, PDOS_DI };
enum { PDOS_ES, PDOS_CS, PDOS_SS, PDOS_DS };

/* flags */
#define PDOS_CF 0x0001u
#define PDOS_PF 0x0004u
#define PDOS_AF 0x0010u
#define PDOS_ZF 0x0040u
#define PDOS_SF 0x0080u
#define PDOS_TF 0x0100u
#define PDOS_IF 0x0200u
#define PDOS_DF 0x0400u
#define PDOS_OF 0x0800u

/* results of a run */
enum {
    PDOS_X86_OK = 0,          /* reached the stop address */
    PDOS_X86_BUDGET,          /* the instruction budget ran out */
    PDOS_X86_BAD_OPCODE,      /* an opcode outside the set (fault_op, fault_cs:fault_ip) */
    PDOS_X86_INT,             /* an interrupt the hook did not take (fault_op = its number) */
    PDOS_X86_HALT,            /* HLT */
    PDOS_X86_DIVIDE           /* a divide error (INT 0) */
};

typedef struct PdosX86 PdosX86;
struct PdosX86 {
    uint16_t r[8];
    uint16_t s[4];
    uint16_t ip;
    uint16_t fl;
    uint8_t *mem;             /* PDOS_X86_MEM bytes, owned by the caller */
    /* hooks, NULL: IN reads FFh, OUT is dropped, every INT stops the run */
    uint8_t (*in)(void *ctx, uint16_t port);
    void (*out)(void *ctx, uint16_t port, uint8_t value);
    int (*intr)(void *ctx, PdosX86 *m, uint8_t n);   /* 1: done (registers as the service leaves them) */
    void *ctx;
    uint32_t steps;           /* instructions executed, all runs (an idle loop, `LOOP $` or `JMP $+2` / `LOOP`, runs
                               * as one step of the budget and counts all its instructions here) */
    uint16_t fault_cs, fault_ip;
    uint8_t fault_op;
};

/* the linear address of seg:off (20 bits) */
uint32_t pdos_x86_linear(uint16_t seg, uint16_t off);
uint8_t pdos_x86_rd8(const PdosX86 *m, uint16_t seg, uint16_t off);
uint16_t pdos_x86_rd16(const PdosX86 *m, uint16_t seg, uint16_t off);      /* the offset wraps in the segment */
void pdos_x86_wr8(PdosX86 *m, uint16_t seg, uint16_t off, uint8_t v);
void pdos_x86_wr16(PdosX86 *m, uint16_t seg, uint16_t off, uint16_t v);

/* one instruction (with its prefixes; a REP string instruction runs to its end) */
int pdos_x86_step(PdosX86 *m);

/* runs until CS:IP is stop_cs:stop_ip (checked before each instruction), a fault, or `budget` instructions */
int pdos_x86_run(PdosX86 *m, uint16_t stop_cs, uint16_t stop_ip, uint32_t budget);

/* a far cdecl call: pushes args[nargs-1] .. args[0], a far return to the sentinel PDOS_X86_SENTINEL_CS:_IP,
 * jumps to cs:ip and runs; on PDOS_X86_OK removes the arguments (the caller's add sp).  The result is in r[AX]
 * (and r[DX]).  SS:SP must hold a usable stack. */
#define PDOS_X86_SENTINEL_CS 0xF000u
#define PDOS_X86_SENTINEL_IP 0xFFF0u
int pdos_x86_farcall(PdosX86 *m, uint16_t cs, uint16_t ip, const uint16_t *args, unsigned nargs, uint32_t budget);

#endif /* PDOS_X86_H */
