/*
 * patari_music_glue.c - civ64's own part of present/patari_music.c: it runs the Atari ST game's sound driver, which
 * recomp/editions68k.py recompiles from your GAME.PRG into the marked place below, for patari_music.h.
 *
 * The driver sees the 68000's 24-bit addresses: the program's text and data (the caller's copy, written only in the
 * driver's own block), a small stack of its own, and the sound chip at FF8800 (the register number) and FF8802 (the
 * value).  Everything else reads 0 and is not written.  Portable C.
 */
#include "patari_music.h"

#include <string.h>

#define BLOCK_BYTES 0x108u              /* the driver's variables, from PATARI_MUSIC_BLOCK */
#define CHIP_SELECT 0xFF8800u
#define CHIP_DATA 0xFF8802u
#define STACK_BASE 0xF00000u
#define STACK_BYTES 1024u
#define ENTRY_DOSOUND 0x696DCu
#define ENTRY_MUSIC 0x6974Cu

typedef struct M68Env {
    PatariMusic *m;
    uint8_t chip_register;
    uint8_t stack[STACK_BYTES];
} M68Env;

static uint32_t mem_r8(M68Env *e, uint32_t a)
{
    a &= 0xFFFFFFu;
    if (a >= STACK_BASE) return a - STACK_BASE < STACK_BYTES ? e->stack[a - STACK_BASE] : 0u;
    return patari_music_byte(e->m, a);
}

static void mem_w8(M68Env *e, uint32_t a, uint32_t v)
{
    uint8_t b = (uint8_t)(v & 0xFFu);
    a &= 0xFFFFFFu;
    if (a == CHIP_SELECT) {
        e->chip_register = b;
    } else if (a == CHIP_DATA) {
        patari_ym_write(e->m->ym, e->chip_register, b);
    } else if (a >= STACK_BASE) {
        if (a - STACK_BASE < STACK_BYTES) e->stack[a - STACK_BASE] = b;
    } else if (a >= PATARI_MUSIC_BLOCK && a - PATARI_MUSIC_BLOCK < BLOCK_BYTES &&
               a - PATARI_MUSIC_BASE < e->m->size) {
        e->m->mem[a - PATARI_MUSIC_BASE] = b;
    }
}

static uint32_t mem_r16(M68Env *e, uint32_t a)
{
    return (mem_r8(e, a) << 8) | mem_r8(e, a + 1u);
}

static uint32_t mem_r32(M68Env *e, uint32_t a)
{
    return (mem_r16(e, a) << 16) | mem_r16(e, a + 2u);
}

static void mem_w16(M68Env *e, uint32_t a, uint32_t v)
{
    mem_w8(e, a, v >> 8);
    mem_w8(e, a + 1u, v);
}

static void mem_w32(M68Env *e, uint32_t a, uint32_t v)
{
    mem_w16(e, a, v >> 16);
    mem_w16(e, a + 2u, v);
}

/* @RECOMPILED@ */

/* ---- patari_music.h ---- */

static void start(M68 *c, M68Env *e, PatariMusic *m)
{
    memset(c, 0, sizeof *c);
    c->e = e;
    c->a[7] = STACK_BASE + STACK_BYTES;
    e->m = m;
    e->chip_register = 0u;
}

void patari_music_init(PatariMusic *m, uint8_t *mem, uint32_t size, PatariYm *ym)
{
    m->mem = mem;
    m->size = size;
    m->ym = ym;
}

uint8_t patari_music_byte(const PatariMusic *m, uint32_t address)
{
    if (address < PATARI_MUSIC_BASE || address - PATARI_MUSIC_BASE >= m->size) return 0u;
    return m->mem[address - PATARI_MUSIC_BASE];
}

void patari_music_dosound(PatariMusic *m, unsigned id)
{
    M68Env e;
    M68 c;
    start(&c, &e, m);
    c.a[7] -= 2u;                       /* the C caller's argument: a word */
    mem_w16(&e, c.a[7], id);
    m68_call(&c, ENTRY_DOSOUND);
}

void patari_music_vbl(PatariMusic *m)
{
    M68Env e;
    M68 c;
    start(&c, &e, m);
    m68_call(&c, ENTRY_MUSIC);
}
