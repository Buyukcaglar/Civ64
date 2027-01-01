/*
 * pamiga_med_glue.c - civ64's own part of present/pamiga_med.c: it runs the Amiga game's music player (hunk 111 of
 * `game`), which recomp/editions68k.py recompiles from your copy into the marked place below, for pamiga_med.h.
 *
 * The player sees the 68000's 24-bit addresses: its own hunk, the module playing (a copy, whose pointers the player
 * relocates), a stack, Paula and the CIA chips, which pamiga_paula.h and the fields `latch` and `running` stand for,
 * and two system libraries, of which it uses three calls.  Everything else reads 0 and is not written.  The hunk's
 * variables are one set, as in the game: the PamigaMed that pamiga_med_init took last is the one that plays.  The
 * player's words are copied into that PamigaMed after every call; its `trk` is not filled.  Portable C.
 */
#include "pamiga_med.h"

#include <string.h>

/* ---- the address space ---- */
#define IMAGE_BASE 0xBA000u
#define IMAGE_SIZE 4580u
#define MODULE_BASE 0x200000u
#define MODULE_MAX 32768u               /* the release's largest module has 17,766 bytes */
#define STACK_BASE 0xF00000u
#define STACK_BYTES 1024u
#define EXEC_BASE 0x780000u             /* exec.library and ciab.resource: only the calls below exist there */
#define CIAB_BASE 0x790000u
#define EXEC_POINTER 4u                 /* the machine's one fixed address: exec's base */
#define EXEC_VBLANK_FREQUENCY (EXEC_BASE + 0x212u)
#define EXEC_OPEN_RESOURCE (EXEC_BASE - 0x1F2u)
#define CIAB_ADD_VECTOR (CIAB_BASE - 6u)

/* ---- the chips (Amiga Hardware Reference Manual) ---- */
#define CUSTOM 0xDFF000u
#define VHPOSR (CUSTOM + 0x006u)        /* the raster's line in the high byte */
#define DMACON (CUSTOM + 0x096u)
#define AUDIO (CUSTOM + 0x0A0u)         /* four channels of 10h bytes: LC, LEN, PER, VOL */
#define CIAA_PRA 0xBFE001u              /* bit 1: the LED filter off */
#define CIAB_TIMER_LOW 0xBFD600u        /* timer B, its control register's bit 0 starts it */
#define CIAB_TIMER_HIGH 0xBFD700u
#define CIAB_TIMER_CONTROL 0xBFDF00u

/* ---- the player's entries and variables (docs/amiga-audio-record.md 3) ---- */
#define ENTRY_INIT 0xBAEB4u
#define ENTRY_RELOC 0xBA0B0u
#define ENTRY_PLAY 0xBAEEAu
#define ENTRY_STOP 0xBAF72u
#define ENTRY_INTERRUPT 0xBA7D8u
#define VAR_DMA 0xBA576u
#define VAR_TRACKS 0xBA7D0u
#define VAR_LASTLINE 0xBA7D2u
#define VAR_COUNTER 0xBA7D4u
#define VAR_NEXT 0xBA7D5u
#define VAR_LINE 0xBABC0u
#define VAR_BLOCK 0xBABC2u
#define VAR_POSITION 0xBABC4u
#define VAR_STATE 0xBABC6u
#define VAR_DIVIDEND 0xBAC04u
#define VAR_MODULE 0xBB060u
#define VAR_HOLD 0xBB15Au
#define VAR_DECAY 0xBB199u
#define SONG_TICKS 0x301u               /* a song's ticks a line */

typedef struct M68Env {
    PamigaMed *m;
    const uint8_t *given;               /* the caller's module, which Paula reads */
    uint32_t size;
    uint8_t raster;
    uint8_t image[IMAGE_SIZE];
    uint8_t module[MODULE_MAX];
    uint8_t stack[STACK_BYTES];
} M68Env;

static M68Env g_env;

static uint8_t *ram(M68Env *e, uint32_t a)
{
    if (a >= IMAGE_BASE && a - IMAGE_BASE < IMAGE_SIZE) return &e->image[a - IMAGE_BASE];
    if (a >= MODULE_BASE && a - MODULE_BASE < e->size) return &e->module[a - MODULE_BASE];
    if (a >= STACK_BASE && a - STACK_BASE < STACK_BYTES) return &e->stack[a - STACK_BASE];
    return NULL;
}

static uint32_t mem_r8(M68Env *e, uint32_t a)
{
    const uint8_t *p;
    a &= 0xFFFFFFu;
    p = ram(e, a);
    if (p != NULL) return *p;
    if (a == VHPOSR) return e->raster++;                        /* the player waits for the next line */
    if (a == CIAA_PRA) return e->m->paula.led ? 0u : 2u;
    if (a == CIAB_TIMER_CONTROL) return e->m->running;
    if (a == EXEC_VBLANK_FREQUENCY) return 50u;                 /* a PAL machine */
    return 0u;
}

static void chip_byte(M68Env *e, uint32_t a, uint32_t v)
{
    PamigaMed *m = e->m;
    if (a == CIAA_PRA) {
        pamiga_paula_led(&m->paula, (v & 2u) == 0u);
    } else if (a == CIAB_TIMER_LOW) {
        m->latch = (uint16_t)((m->latch & 0xFF00u) | v);
    } else if (a == CIAB_TIMER_HIGH) {
        m->latch = (uint16_t)((m->latch & 0x00FFu) | (v << 8));
    } else if (a == CIAB_TIMER_CONTROL) {
        m->running = (uint8_t)(v & 1u);
    } else if (a >= AUDIO && a < AUDIO + 0x40u && (a & 0xFu) == 9u) {
        pamiga_paula_vol(&m->paula, (a - AUDIO) >> 4, (uint16_t)v);     /* VOL's low byte */
    }
}

static void mem_w8(M68Env *e, uint32_t a, uint32_t v)
{
    uint8_t *p;
    a &= 0xFFFFFFu;
    p = ram(e, a);
    if (p != NULL) *p = (uint8_t)(v & 0xFFu);
    else chip_byte(e, a, v & 0xFFu);
}

static uint32_t mem_r16(M68Env *e, uint32_t a)
{
    uint32_t hi = mem_r8(e, a);
    return (hi << 8) | mem_r8(e, a + 1u);
}

static uint32_t mem_r32(M68Env *e, uint32_t a)
{
    uint32_t hi;
    if (a == EXEC_POINTER) return EXEC_BASE;
    hi = mem_r16(e, a);
    return (hi << 16) | mem_r16(e, a + 2u);
}

static void mem_w16(M68Env *e, uint32_t a, uint32_t v)
{
    a &= 0xFFFFFFu;
    v &= 0xFFFFu;
    if (a == DMACON) {
        pamiga_paula_dmacon(&e->m->paula, (uint16_t)v);
    } else if (a >= AUDIO && a < AUDIO + 0x40u) {
        unsigned ch = (a - AUDIO) >> 4;
        switch (a & 0xFu) {
        case 4u: pamiga_paula_len(&e->m->paula, ch, (uint16_t)v); break;
        case 6u: pamiga_paula_per(&e->m->paula, ch, (uint16_t)v); break;
        case 8u: pamiga_paula_vol(&e->m->paula, ch, (uint16_t)v); break;
        default: break;
        }
    } else {
        mem_w8(e, a, v >> 8);
        mem_w8(e, a + 1u, v);
    }
}

/* an address the player gives to Paula, as an offset into the caller's module; its empty sample, which lies in the
 * hunk, is the zero bytes after the module */
static uint32_t sample_address(const M68Env *e, uint32_t a)
{
    return a >= MODULE_BASE && a - MODULE_BASE < MODULE_MAX ? a - MODULE_BASE : e->m->empty;
}

static void mem_w32(M68Env *e, uint32_t a, uint32_t v)
{
    a &= 0xFFFFFFu;
    if (a >= AUDIO && a < AUDIO + 0x40u && (a & 0xFu) == 0u) {
        pamiga_paula_lc(&e->m->paula, (a - AUDIO) >> 4, sample_address(e, v));
    } else {
        mem_w16(e, a, v >> 16);
        mem_w16(e, a + 2u, v);
    }
}

/* the system's routines: OpenResource gives ciab.resource, AddICRVector takes the timer (0) */
static int mem_call(M68Env *e, uint32_t pc, uint32_t *d)
{
    (void)e;
    if (pc == EXEC_OPEN_RESOURCE) d[0] = CIAB_BASE;
    else if (pc == CIAB_ADD_VECTOR) d[0] = 0u;
    else return 0;
    return 1;
}

/* @RECOMPILED@ */

/* ---- running it ---- */

/* the player's words as pamiga_med.h shows them */
static void show(M68Env *e)
{
    PamigaMed *m = e->m;
    uint32_t module = mem_r32(e, VAR_MODULE);
    m->mod = module != 0u ? e->given : NULL;
    m->counter = (uint8_t)mem_r8(e, VAR_COUNTER);
    m->next = (int8_t)(uint8_t)mem_r8(e, VAR_NEXT);
    m->tracks = (uint16_t)mem_r16(e, VAR_TRACKS);
    m->lastline = (uint16_t)mem_r16(e, VAR_LASTLINE);
    m->line = (uint16_t)mem_r16(e, VAR_LINE);
    m->block = (uint16_t)mem_r16(e, VAR_BLOCK);
    m->pos = (uint16_t)mem_r16(e, VAR_POSITION);
    m->state = (uint16_t)mem_r16(e, VAR_STATE);
    m->dma = (uint16_t)mem_r16(e, VAR_DMA);
    m->dividend = mem_r32(e, VAR_DIVIDEND);
    if (module != 0u) m->tempo2 = (uint8_t)mem_r8(e, MODULE_BASE + m->song + SONG_TICKS);
}

static void call(M68Env *e, uint32_t entry, uint32_t argument)
{
    M68 c;
    memset(&c, 0, sizeof c);
    c.e = e;
    c.a[7] = STACK_BASE + STACK_BYTES - 4u;
    mem_w32(e, c.a[7], argument);
    m68_call(&c, entry);
}

void pamiga_med_init(PamigaMed *m)
{
    memset(m, 0, sizeof *m);
    pamiga_paula_reset(&m->paula, NULL, 0u);
    memset(&g_env, 0, sizeof g_env);
    memcpy(g_env.image, g_image, sizeof g_env.image);
    g_env.m = m;
    call(&g_env, ENTRY_INIT, 0u);
    show(&g_env);
}

void pamiga_med_play(PamigaMed *m, const uint8_t *mod, uint32_t size)
{
    if (g_env.m != m || mod == NULL || size > MODULE_MAX || size < 12u) return;
    m->running = 0u;
    memcpy(g_env.module, mod, size);
    g_env.given = mod;
    g_env.size = size;
    m->size = size;
    m->song = mem_r32(&g_env, MODULE_BASE + 8u);        /* before the relocation: an offset */
    m->empty = (size + 1u) & ~1u;
    m->paula.mem = mod;
    m->paula.size = size + PAMIGA_MED_PAD;
    call(&g_env, ENTRY_RELOC, MODULE_BASE);
    call(&g_env, ENTRY_PLAY, MODULE_BASE);
    memcpy(m->hold, &g_env.image[VAR_HOLD - IMAGE_BASE], sizeof m->hold);
    memcpy(m->decay, &g_env.image[VAR_DECAY - IMAGE_BASE], sizeof m->decay);
    show(&g_env);
}

void pamiga_med_stop(PamigaMed *m)
{
    if (g_env.m != m) return;
    call(&g_env, ENTRY_STOP, 0u);
    show(&g_env);
}

void pamiga_med_interrupt(PamigaMed *m)
{
    if (g_env.m != m || !m->running) return;
    call(&g_env, ENTRY_INTERRUPT, 0u);
    show(&g_env);
}

uint32_t pamiga_med_period(const PamigaMed *m)
{
    return m->running ? (uint32_t)m->latch + 1u : 0u;   /* a CIA timer counts its latch and the step through 0 */
}

/* ---- the check of a module (the MMD0 format): civ64's own, before a file is taken ---- */

typedef struct Span {
    const uint8_t *b;
    uint32_t size;
    int ok;                             /* cleared by the first read or range outside the file */
} Span;

static void need(Span *s, uint32_t at, uint64_t bytes)
{
    if ((uint64_t)at + bytes > s->size) s->ok = 0;
}

static uint32_t number(Span *s, uint32_t at, unsigned bytes)
{
    uint32_t v = 0u;
    need(s, at, bytes);
    if (!s->ok) return 0u;
    while (bytes-- != 0u) v = (v << 8) | s->b[at++];
    return v;
}

/* a pointer of the file: an even offset */
static uint32_t pointer(Span *s, uint32_t at)
{
    uint32_t v = number(s, at, 4u);
    if ((v & 1u) != 0u) s->ok = 0;
    return v;
}

static void limits(Span *s, uint32_t v, uint32_t least, uint32_t most)
{
    if (v < least || v > most) s->ok = 0;
}

/* a sampled sound: its length, its type 0 and the samples */
static void check_sample(Span *s, uint32_t at)
{
    need(s, at, 6u + (uint64_t)number(s, at, 4u));
    limits(s, number(s, at + 4u, 2u), 0u, 0u);
}

/* a synth sound: its tables and waveforms, whose pointers count from the sound; a hybrid's first is a sample */
static void check_synth(Span *s, uint32_t at, int hybrid)
{
    uint32_t forms = number(s, at + 0x14u, 2u), i;
    limits(s, forms, 0u, 64u);
    need(s, at, 0x116u + 4u * (uint64_t)forms);
    for (i = 0u; s->ok && i < forms; i++) {
        uint32_t form = at + pointer(s, at + 0x116u + 4u * i);
        if (hybrid && i == 0u) check_sample(s, form);
        else need(s, form, 2u + 2u * (uint64_t)number(s, form, 2u));
    }
}

int pamiga_med_check(const uint8_t *mod, uint32_t size)
{
    Span s;
    uint32_t song, blocks, sounds, expansion, count, i;
    if (mod == NULL || size > MODULE_MAX) return -1;
    s.b = mod;
    s.size = size;
    s.ok = 1;
    limits(&s, number(&s, 0u, 4u), 0x4D4D4430u, 0x4D4D4430u);           /* "MMD0" */
    song = pointer(&s, 0x08u);
    blocks = pointer(&s, 0x10u);
    sounds = pointer(&s, 0x18u);
    expansion = pointer(&s, 0x20u);
    need(&s, song, 0x314u);
    limits(&s, number(&s, song + 0x1FAu, 2u), 1u, 256u);                /* the play sequence */
    limits(&s, number(&s, song + 0x2FCu, 2u), 1u, 255u);                /* the tempo */
    count = number(&s, song + 0x1F8u, 2u);
    limits(&s, count, 1u, 255u);
    for (i = 0u; s.ok && i < count; i++) {
        uint32_t block = number(&s, blocks + 4u * i, 4u);
        if (block != 0u) {                                              /* tracks, lines less one, 3 bytes a note */
            uint32_t tracks = number(&s, block, 1u), lines = number(&s, block + 1u, 1u) + 1u;
            limits(&s, tracks, 0u, 4u);
            need(&s, block, 2u + 3u * (uint64_t)(tracks != 0u ? tracks : 1u) * lines);
        }
    }
    count = number(&s, song + 0x313u, 1u);
    limits(&s, count, 1u, 63u);
    for (i = 0u; s.ok && i < count; i++) {
        uint32_t sound = pointer(&s, sounds + 4u * i), type;
        if (sound == 0u) continue;
        type = number(&s, sound + 4u, 2u);
        if (type == 0xFFFFu || type == 0xFFFEu) check_synth(&s, sound, type == 0xFFFEu);
        else check_sample(&s, sound);
    }
    if (s.ok && expansion != 0u) {                                      /* each sound's hold and decay */
        uint32_t rows = number(&s, expansion + 4u, 4u), step = number(&s, expansion + 10u, 2u);
        count = number(&s, expansion + 8u, 2u);
        if (rows != 0u && count != 0u) {
            limits(&s, count, 1u, 63u);
            need(&s, rows, (uint64_t)step * (count - 1u) + 2u);
        }
    }
    return s.ok ? 0 : -1;
}
