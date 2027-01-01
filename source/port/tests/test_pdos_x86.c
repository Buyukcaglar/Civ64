/*
 * test_pdos_x86.c - the 8086 interpreter of present/dos/pdos_x86.h (OPT-AUDIO-IBM-02,
 * docs/dos-audio-ibm-record.md 6): hand-assembled vectors for the arithmetic and its flags, the rotates of the
 * sound driver's random word, multiplication and division, the string instructions, branches, calls and the
 * far-call sentinel, ports, interrupts, faults and the budget, idle loops as one step.  No DOS byte.
 *
 * Usage: test_pdos_x86 <gamedata> <outdir>   (the arguments are not used)
 */
#include <stdio.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_x86.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

#define CODE_SEG 0x2000u
#define STACK_SEG 0x3000u

static PdosX86 g_m;
static uint8_t g_ports[0x400];
static uint16_t g_last_port;
static int g_ints;

static uint8_t t_in(void *ctx, uint16_t port)
{
    (void)ctx;
    return g_ports[port & 0x3FFu];
}

static void t_out(void *ctx, uint16_t port, uint8_t v)
{
    (void)ctx;
    g_ports[port & 0x3FFu] = v;
    g_last_port = port;
}

static int t_int(void *ctx, PdosX86 *m, uint8_t n)
{
    (void)ctx;
    if (n == 0x60u) {                       /* a test service: AX += 1 */
        m->r[PDOS_AX] = (uint16_t)(m->r[PDOS_AX] + 1u);
        g_ints++;
        return 1;
    }
    return 0;
}

static void reset(void)
{
    uint8_t *mem = g_m.mem;
    memset(mem, 0, PDOS_X86_MEM);
    memset(&g_m, 0, sizeof g_m);
    g_m.mem = mem;
    g_m.in = t_in;
    g_m.out = t_out;
    g_m.intr = t_int;
    g_m.s[PDOS_SS] = STACK_SEG;
    g_m.s[PDOS_DS] = 0x4000u;
    g_m.s[PDOS_ES] = 0x5000u;
    g_m.r[PDOS_SP] = 0xFFF0u;
}

/* code ending in RETF, far-called with args; the result of pdos_x86_farcall */
static int run(const uint8_t *code, size_t n, const uint16_t *args, unsigned nargs)
{
    memcpy(g_m.mem + pdos_x86_linear(CODE_SEG, 0), code, n);
    return pdos_x86_farcall(&g_m, CODE_SEG, 0, args, nargs, 100000u);
}

#define RUN(...)                                                                                   \
    do {                                                                                           \
        static const uint8_t c_[] = {__VA_ARGS__};                                                 \
        rc = run(c_, sizeof c_, NULL, 0);                                                          \
    } while (0)

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    int rc;
    uint16_t x;
    int i;
    (void)argc;
    (void)argv;
    g_m.mem = (uint8_t *)host_alloc(PDOS_X86_MEM);

    /* ADD/SUB and their flags */
    reset();
    RUN(0xB8, 0xFF, 0x7F, 0x05, 0x01, 0x00, 0xCB);              /* mov ax,7FFFh; add ax,1; retf */
    CHECK(rc == PDOS_X86_OK && g_m.r[PDOS_AX] == 0x8000u, "add: AX %04X rc %d", g_m.r[PDOS_AX], rc);
    CHECK((g_m.fl & (PDOS_OF | PDOS_SF | PDOS_ZF | PDOS_CF | PDOS_AF)) == (PDOS_OF | PDOS_SF | PDOS_AF),
          "add 7FFFh+1: OF SF AF, no ZF CF (fl %04X)", g_m.fl);
    reset();
    RUN(0xB0, 0x00, 0x2C, 0x01, 0xCB);                          /* mov al,0; sub al,1 */
    CHECK(g_m.r[PDOS_AX] == 0x00FFu && (g_m.fl & (PDOS_CF | PDOS_SF | PDOS_ZF | PDOS_OF)) == (PDOS_CF | PDOS_SF),
          "sub 0-1: AL FFh, CF SF (fl %04X)", g_m.fl);
    reset();
    RUN(0xB8, 0x00, 0x80, 0x3D, 0x01, 0x00, 0xCB);              /* mov ax,8000h; cmp ax,1 */
    CHECK(g_m.r[PDOS_AX] == 0x8000u && (g_m.fl & (PDOS_OF | PDOS_CF | PDOS_ZF)) == PDOS_OF,
          "cmp 8000h,1: OF only, AX kept (fl %04X)", g_m.fl);
    reset();
    /* stc; mov ax,0FFFFh; mov dx,0; add ax,1; adc dx,0 -> DX:AX = 1:0 */
    RUN(0xF9, 0xB8, 0xFF, 0xFF, 0xBA, 0x00, 0x00, 0x05, 0x01, 0x00, 0x83, 0xD2, 0x00, 0xCB);
    CHECK(g_m.r[PDOS_AX] == 0u && g_m.r[PDOS_DX] == 1u, "add/adc carry chain: DX:AX %04X:%04X",
          g_m.r[PDOS_DX], g_m.r[PDOS_AX]);
    reset();
    /* stc; mov al,5; sbb al,5 -> FFh, CF */
    RUN(0xF9, 0xB0, 0x05, 0x1C, 0x05, 0xCB);
    CHECK((g_m.r[PDOS_AX] & 0xFFu) == 0xFFu && (g_m.fl & PDOS_CF) != 0u, "sbb with borrow in: AL FFh, CF");
    reset();
    /* mov bl,0FFh; inc bl -> 0, ZF, CF kept clear after clc */
    RUN(0xF8, 0xB3, 0xFF, 0xFE, 0xC3, 0xCB);
    CHECK((g_m.r[PDOS_BX] & 0xFFu) == 0u && (g_m.fl & (PDOS_ZF | PDOS_CF)) == PDOS_ZF, "inc bl: ZF, CF untouched");
    reset();
    /* mov ax,8000h; neg ax -> 8000h, OF CF */
    RUN(0xB8, 0x00, 0x80, 0xF7, 0xD8, 0xCB);
    CHECK(g_m.r[PDOS_AX] == 0x8000u && (g_m.fl & (PDOS_OF | PDOS_CF)) == (PDOS_OF | PDOS_CF), "neg 8000h: OF CF");
    reset();
    /* mov al,0F0h; and al,3Ch -> 30h, PF (two bits), CF OF clear */
    RUN(0xF9, 0xB0, 0xF0, 0x24, 0x3C, 0xCB);
    CHECK((g_m.r[PDOS_AX] & 0xFFu) == 0x30u && (g_m.fl & (PDOS_PF | PDOS_CF | PDOS_OF)) == PDOS_PF,
          "and: 30h, PF, CF and OF cleared");

    /* the sound driver's random word (ISOUND 0285..0292): x = ror3(x + 9248h), from 1234h */
    reset();
    {
        static const uint8_t c[] = {0x8B, 0xC1, 0x05, 0x48, 0x92, 0xD1, 0xC8, 0xD1, 0xC8, 0xD1, 0xC8, 0xCB};
        uint16_t want = 0x1234u;
        int ok = 1;
        g_m.r[PDOS_CX] = 0x1234u;                           /* mov ax,cx; add ax,9248h; ror ax,1 x3; retf */
        for (i = 0; i < 50; i++) {
            rc = run(c, sizeof c, NULL, 0);
            want = (uint16_t)(want + 0x9248u);
            want = (uint16_t)((want >> 3) | (want << 13));
            ok = ok && rc == PDOS_X86_OK && g_m.r[PDOS_AX] == want;
            g_m.r[PDOS_CX] = g_m.r[PDOS_AX];
        }
        CHECK(ok, "ror3(x + 9248h) 50 times from 1234h");
    }
    reset();
    /* mov ax,8001h; rol ax,1 -> 0003h, CF; then mov cl,4; shl al,cl -> 30h; shr: CF the last bit out */
    RUN(0xB8, 0x01, 0x80, 0xD1, 0xC0, 0xCB);
    CHECK(g_m.r[PDOS_AX] == 0x0003u && (g_m.fl & PDOS_CF) != 0u && (g_m.fl & PDOS_OF) != 0u,
          "rol 8001h: 0003h, CF, OF (fl %04X)", g_m.fl);
    reset();
    RUN(0xB0, 0x93, 0xB1, 0x04, 0xD2, 0xE0, 0xCB);              /* mov al,93h; mov cl,4; shl al,cl */
    CHECK((g_m.r[PDOS_AX] & 0xFFu) == 0x30u && (g_m.fl & PDOS_CF) != 0u, "shl al,4: 30h, CF the last bit out");
    reset();
    RUN(0xB8, 0x00, 0x0F, 0xB1, 0x08, 0xD3, 0xE8, 0xCB);        /* mov ax,0F00h; mov cl,8; shr ax,cl */
    CHECK(g_m.r[PDOS_AX] == 0x000Fu && (g_m.fl & PDOS_CF) == 0u, "shr ax,8: 000Fh");
    reset();
    RUN(0xB0, 0x81, 0xD0, 0xF8, 0xCB);                          /* mov al,81h; sar al,1 */
    CHECK((g_m.r[PDOS_AX] & 0xFFu) == 0xC0u && (g_m.fl & PDOS_CF) != 0u, "sar 81h: C0h, CF");
    reset();
    RUN(0xF9, 0xB0, 0x80, 0xD0, 0xD0, 0xCB);                    /* stc; mov al,80h; rcl al,1 */
    CHECK((g_m.r[PDOS_AX] & 0xFFu) == 0x01u && (g_m.fl & PDOS_CF) != 0u, "rcl 80h with CF: 01h, CF");

    /* multiply and divide */
    reset();
    RUN(0xB8, 0x34, 0x12, 0xBB, 0x10, 0x00, 0xF7, 0xE3, 0xCB);  /* mov ax,1234h; mov bx,10h; mul bx */
    CHECK(g_m.r[PDOS_AX] == 0x2340u && g_m.r[PDOS_DX] == 0x0001u && (g_m.fl & PDOS_CF) != 0u,
          "mul: DX:AX 0001:2340, CF");
    reset();
    RUN(0xB0, 0xFE, 0xB3, 0x03, 0xF6, 0xEB, 0xCB);              /* mov al,-2; mov bl,3; imul bl */
    CHECK(g_m.r[PDOS_AX] == 0xFFFAu && (g_m.fl & PDOS_CF) == 0u, "imul 8: -6 fits, no CF");
    reset();
    /* mov dx,0; mov ax,100; mov bx,7; div bx -> 14 r 2 */
    RUN(0xBA, 0x00, 0x00, 0xB8, 0x64, 0x00, 0xBB, 0x07, 0x00, 0xF7, 0xF3, 0xCB);
    CHECK(g_m.r[PDOS_AX] == 14u && g_m.r[PDOS_DX] == 2u, "div: 100/7 = 14 r 2");
    reset();
    RUN(0xB8, 0xF9, 0xFF, 0xB3, 0x02, 0xF6, 0xFB, 0xCB);        /* mov ax,-7; mov bl,2; idiv bl -> AL -3, AH -1 */
    CHECK(g_m.r[PDOS_AX] == 0xFFFDu, "idiv 8: -7/2 = -3 r -1 (AX %04X)", g_m.r[PDOS_AX]);
    reset();
    RUN(0xB0, 0x01, 0xB3, 0x00, 0xF6, 0xF3, 0xCB);              /* div bl by 0 */
    CHECK(rc == PDOS_X86_DIVIDE && g_m.fault_ip == 4u, "div by 0: a divide error at its instruction");
    reset();
    RUN(0xB8, 0x05, 0x00, 0x6B, 0xC0, 0xFD, 0xCB);              /* mov ax,5; imul ax,ax,-3 (80186) */
    CHECK(g_m.r[PDOS_AX] == 0xFFF1u, "imul r,rm,imm8: -15");

    /* addressing: [bp+si+disp8] uses SS; a CS override; LEA; XLAT */
    reset();
    pdos_x86_wr16(&g_m, STACK_SEG, 0x0105u, 0xBEEFu);
    pdos_x86_wr16(&g_m, CODE_SEG, 0x0040u, 0x1357u);
    pdos_x86_wr8(&g_m, 0x4000u, 0x0203u, 0x77u);
    /* mov bp,100h; mov si,3; mov ax,[bp+si+2]; mov bx,40h; mov cx,cs:[bx]; lea dx,[bp+si+7];
       mov bx,200h; mov al,3; xlat; retf */
    RUN(0xBD, 0x00, 0x01, 0xBE, 0x03, 0x00, 0x8B, 0x42, 0x02, 0xBB, 0x40, 0x00, 0x2E, 0x8B, 0x0F,
        0x8D, 0x52, 0x07, 0xBB, 0x00, 0x02, 0xB0, 0x03, 0xD7, 0xCB);
    CHECK(rc == PDOS_X86_OK && g_m.r[PDOS_CX] == 0x1357u && g_m.r[PDOS_DX] == 0x010Au &&
              g_m.r[PDOS_AX] == 0xBE77u,
          "[bp+si+2] through SS, cs:[bx], lea, xlat (CX %04X DX %04X AX %04X)", g_m.r[PDOS_CX], g_m.r[PDOS_DX],
          g_m.r[PDOS_AX]);
    reset();
    pdos_x86_wr16(&g_m, 0x4000u, 0x0010u, 0x1111u);
    pdos_x86_wr16(&g_m, 0x4000u, 0x0012u, 0x6000u);
    RUN(0xC4, 0x3E, 0x10, 0x00, 0xCB);                          /* les di,[10h] */
    CHECK(g_m.r[PDOS_DI] == 0x1111u && g_m.s[PDOS_ES] == 0x6000u, "les");

    /* strings */
    reset();
    for (i = 0; i < 8; i++) {
        pdos_x86_wr8(&g_m, 0x4000u, (uint16_t)(0x100 + i), (uint8_t)(i + 1));
    }
    /* cld; mov si,100h; mov di,0; mov cx,8; rep movsb; mov di,20h; mov ax,0A5A5h; mov cx,3; rep stosw;
       mov di,0; mov al,5; mov cx,8; repne scasb; retf */
    RUN(0xFC, 0xBE, 0x00, 0x01, 0xBF, 0x00, 0x00, 0xB9, 0x08, 0x00, 0xF3, 0xA4, 0xBF, 0x20, 0x00, 0xB8, 0xA5,
        0xA5, 0xB9, 0x03, 0x00, 0xF3, 0xAB, 0xBF, 0x00, 0x00, 0xB0, 0x05, 0xB9, 0x08, 0x00, 0xF2, 0xAE, 0xCB);
    CHECK(pdos_x86_rd8(&g_m, 0x5000u, 7u) == 8u && pdos_x86_rd16(&g_m, 0x5000u, 0x24u) == 0xA5A5u &&
              pdos_x86_rd16(&g_m, 0x5000u, 0x26u) == 0u,
          "rep movsb, rep stosw");
    CHECK(g_m.r[PDOS_DI] == 5u && g_m.r[PDOS_CX] == 3u && (g_m.fl & PDOS_ZF) != 0u,
          "repne scasb stops after the match (DI %u CX %u)", g_m.r[PDOS_DI], g_m.r[PDOS_CX]);

    /* branches: signed and unsigned, LOOP, JCXZ */
    reset();
    /* mov ax,-1; cmp ax,1; jg +2; mov bl,1; cmp ax,1; ja +2; mov bh,1; retf -> BL 1 (not greater), BH 0 */
    RUN(0xB8, 0xFF, 0xFF, 0x3D, 0x01, 0x00, 0x7F, 0x02, 0xB3, 0x01, 0x3D, 0x01, 0x00, 0x77, 0x02, 0xB7, 0x01,
        0xCB);
    CHECK(g_m.r[PDOS_BX] == 0x0001u, "jg signed (not taken), ja unsigned (taken): BX %04X", g_m.r[PDOS_BX]);
    reset();
    RUN(0xB9, 0x05, 0x00, 0x31, 0xC0, 0x40, 0xE2, 0xFD, 0xE3, 0x01, 0x90, 0xCB);   /* loop 5 times; jcxz */
    CHECK(g_m.r[PDOS_AX] == 5u && g_m.r[PDOS_CX] == 0u, "loop: AX 5");
    reset();
    RUN(0xB9, 0x03, 0x00, 0x31, 0xC0, 0x40, 0x90, 0xE2, 0xFC, 0xCB);   /* loop -4 to an inc ax, not a jmp $+2 */
    CHECK(g_m.r[PDOS_AX] == 3u && g_m.r[PDOS_CX] == 0u, "loop -4 over a body: AX 3");
    /* idle loops as one step of the budget, all their instructions counted: mov cx,0; loop $ (65,536 times);
       mov cx,16; jmp $+2; loop to that jmp (16 times); retf */
    reset();
    {
        static const uint8_t c[] = {0xB9, 0x00, 0x00, 0xE2, 0xFE, 0xB9, 0x10, 0x00, 0xEB, 0x00, 0xE2, 0xFC, 0xCB};
        memcpy(g_m.mem + pdos_x86_linear(CODE_SEG, 0), c, sizeof c);
        rc = pdos_x86_farcall(&g_m, CODE_SEG, 0, NULL, 0, 10u);
        CHECK(rc == PDOS_X86_OK && g_m.r[PDOS_CX] == 0u && g_m.steps == 1u + 65536u + 1u + 32u + 1u,
              "idle loops: within a budget of 10, %u instructions counted", (unsigned)g_m.steps);
    }

    /* calls: near call/ret, a far call's arguments at [bp+6], RETF's cleanup by the caller */
    reset();
    {
        /* 0: push bp; mov bp,sp; mov ax,[bp+6]; add ax,[bp+8]; call 12h; pop bp; retf
           12h: shl ax,1; ret */
        static const uint8_t c[] = {0x55, 0x8B, 0xEC, 0x8B, 0x46, 0x06, 0x03, 0x46, 0x08, 0xE8, 0x06, 0x00,
                                    0x5D, 0xCB, 0x90, 0x90, 0x90, 0x90, 0xD1, 0xE0, 0xC3};
        static const uint16_t args[] = {30u, 12u};
        uint16_t sp0 = g_m.r[PDOS_SP];
        rc = run(c, sizeof c, args, 2);
        CHECK(rc == PDOS_X86_OK && g_m.r[PDOS_AX] == 84u && g_m.r[PDOS_SP] == sp0,
              "far call (30, 12): (30 + 12) * 2, SP back (%u, SP %04X)", g_m.r[PDOS_AX], g_m.r[PDOS_SP]);
    }
    reset();
    /* call far 2000:0010 (a far proc that sets AX and returns with retf) */
    {
        static const uint8_t c[] = {0x9A, 0x10, 0x00, 0x00, 0x20, 0xCB, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                    0xB8, 0x2A, 0x00, 0xCB};
        rc = run(c, sizeof c, NULL, 0);
        CHECK(rc == PDOS_X86_OK && g_m.r[PDOS_AX] == 42u, "call far imm and retf");
    }
    reset();
    RUN(0x9C, 0x58, 0xCB);                                      /* pushf; pop ax */
    CHECK((g_m.r[PDOS_AX] & 0xF002u) == 0xF002u, "pushf: bits 12..15 and 1 set (8086)");

    /* ports and interrupts */
    reset();
    g_ports[0x61] = 0x30u;
    /* in al,61h; or al,3; out 61h,al; mov al,0B6h; out 43h,al; mov dx,388h; mov al,1; out dx,al; retf */
    RUN(0xE4, 0x61, 0x0C, 0x03, 0xE6, 0x61, 0xB0, 0xB6, 0xE6, 0x43, 0xBA, 0x88, 0x03, 0xB0, 0x01, 0xEE, 0xCB);
    CHECK(g_ports[0x61] == 0x33u && g_ports[0x43] == 0xB6u && g_ports[0x388] == 1u && g_last_port == 0x388u,
          "in, out imm and out dx");
    reset();
    g_ints = 0;
    RUN(0xB8, 0x09, 0x00, 0xCD, 0x60, 0xCB);                    /* int 60h: the hook */
    CHECK(rc == PDOS_X86_OK && g_m.r[PDOS_AX] == 10u && g_ints == 1, "int: the hook serves it");
    reset();
    RUN(0x90, 0xCD, 0x21, 0xCB);                                /* int 21h: not served */
    CHECK(rc == PDOS_X86_INT && g_m.fault_op == 0x21u && g_m.fault_ip == 1u && g_m.ip == 1u,
          "an unserved int stops at its instruction");

    /* faults and the budget */
    reset();
    RUN(0x90, 0x63, 0xCB);                                      /* 63h: not in the set */
    CHECK(rc == PDOS_X86_BAD_OPCODE && g_m.fault_op == 0x63u && g_m.fault_ip == 1u, "bad opcode at its address");
    reset();
    memcpy(g_m.mem + pdos_x86_linear(CODE_SEG, 0), "\xEB\xFE", 2);   /* jmp $ */
    rc = pdos_x86_farcall(&g_m, CODE_SEG, 0, NULL, 0, 1000u);
    CHECK(rc == PDOS_X86_BUDGET, "an endless loop ends at the budget");
    reset();
    RUN(0xF4);                                                  /* hlt */
    CHECK(rc == PDOS_X86_HALT, "hlt");

    /* decimal adjust; CBW/CWD; XCHG */
    reset();
    RUN(0xB0, 0x79, 0x04, 0x35, 0x27, 0xCB);                    /* mov al,79h; add al,35h; daa -> 14h, CF */
    CHECK((g_m.r[PDOS_AX] & 0xFFu) == 0x14u && (g_m.fl & PDOS_CF) != 0u, "daa: 79 + 35 = (1)14");
    reset();
    RUN(0xB0, 0x35, 0x2C, 0x47, 0x2F, 0xCB);                    /* mov al,35h; sub al,47h; das -> 88h, CF */
    CHECK((g_m.r[PDOS_AX] & 0xFFu) == 0x88u && (g_m.fl & PDOS_CF) != 0u, "das: 35 - 47 = 88 borrow");
    reset();
    RUN(0xB8, 0x0F, 0x00, 0x04, 0x00, 0x37, 0xCB);              /* mov ax,000Fh; add al,0; aaa -> 0105h */
    CHECK(g_m.r[PDOS_AX] == 0x0105u, "aaa: 0105h (AX %04X)", g_m.r[PDOS_AX]);
    reset();
    RUN(0xB0, 0x80, 0x98, 0x99, 0x93, 0xCB);                    /* mov al,80h; cbw; cwd; xchg ax,bx */
    CHECK(g_m.r[PDOS_BX] == 0xFF80u && g_m.r[PDOS_DX] == 0xFFFFu, "cbw, cwd, xchg");
    reset();
    /* push 1234h (80186); pop cx; mov ax,cs; retf */
    RUN(0x68, 0x34, 0x12, 0x59, 0x8C, 0xC8, 0xCB);
    x = g_m.r[PDOS_CX];
    CHECK(x == 0x1234u && g_m.r[PDOS_AX] == CODE_SEG, "push imm, pop, mov ax,cs");

    host_free(g_m.mem);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_x86");
}
