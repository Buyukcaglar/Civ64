/*
 * psnes_audio.c - the SNES audio source (psnes_audio.h, docs/snes-audio-record.md 2 and 5): the cartridge's sound
 * bank, the main CPU's side of the ports, the map of the Win16 sound ids and the stream.
 *
 * The SNES game talks to its sound program by transfers: it waits for bit 7 of port 0 (the program is ready), puts a
 * byte or a word in ports 2 and 3, writes 80h to port 0, waits for the program to clear bit 7 (it has the value) and
 * writes 0 to port 0 (C0:0350..04E3). A command is a transfer of its number (port 2), with its argument in port 3
 * for commands 3, 4, 6, 8 and 9; command 1 (the upload) is followed by the destination, the length in bytes and the
 * data, a word a transfer. The source makes the same transfers, one step after each instruction of the sound CPU.
 */
#include "psnes_audio.h"

#include <string.h>
#include "host.h"
#include "psnes_spc.h"
#include "sha256.h"

#define COPIER_HEADER 512u
/* the HiROM bank D3 in the image: its file offset; the sound data's addresses are its offsets */
#define BANK_D3 0x130000u
#define BANK_SIZE 0x10000u
#define PROGRAM 0x2539u                 /* the boot ROM's transfer: one block, then the start */
#define PROGRAM_ARAM 0x0800u
#define BOOT_DESCRIPTORS 0x2DA3u        /* five descriptors of 7 bytes: destination, length, 24-bit source */
#define BOOT_TRANSFERS 5u
#define SONG_TABLE 0x24C7u              /* 38 24-bit pointers to descriptors */
#define DESCRIPTOR_SIZE 7u
#define SONG_ARAM 0x2B00u

#define QUEUE 64u                       /* the queued items */

enum { ITEM_BYTE = 0, ITEM_WORD, ITEM_DATA };

typedef struct Item {
    uint8_t kind;
    uint16_t value;             /* the byte or the word; for data, the bank offset */
    uint16_t words;             /* for data: the words left */
} Item;

static struct {
    int open;
    uint8_t *bank;              /* bank D3 of the image */
    PsnesSpc spc;
    Item queue[QUEUE];
    size_t head, count;
    int busy, waiting_ack;      /* a transfer is in progress; it waits for bit 7 to clear */
    int loaded;                 /* the song in the sound RAM (the SNES game's 0619h), 0 none */
} g;

static unsigned le16(const uint8_t *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

int psnes_audio_pinned(const uint8_t *rom, size_t size)
{
    char hex[65];
    if (rom == NULL)
        return 0;
    if (size == PSNES_AUDIO_ROM_SIZE + COPIER_HEADER) {
        rom += COPIER_HEADER;
        size -= COPIER_HEADER;
    }
    if (size != PSNES_AUDIO_ROM_SIZE)
        return 0;
    sha256_hex(rom, size, hex);
    return memcmp(hex, PSNES_AUDIO_ROM_SHA256, 64u) == 0;
}

/* a descriptor at bank offset `at` whose data lies in bank D3: 1, its fields given */
static int descriptor(const uint8_t *bank, unsigned at, unsigned *dest, unsigned *len, unsigned *src)
{
    unsigned s;
    if (at + DESCRIPTOR_SIZE > BANK_SIZE)
        return 0;
    *dest = le16(bank + at);
    *len = le16(bank + at + 2u);
    s = le16(bank + at + 4u) | ((unsigned)bank[at + 6u] << 16);
    if ((s >> 16) != 0xD3u || *len == 0u || (s & 0xFFFFu) + *len + 1u > BANK_SIZE || *dest + *len > 0x10000u)
        return 0;
    *src = s & 0xFFFFu;
    return 1;
}

/* song n's descriptor offset, 0 none */
static unsigned song_descriptor(const uint8_t *bank, unsigned n)
{
    const uint8_t *p = bank + SONG_TABLE + 3u * n;
    unsigned ptr = le16(p) | ((unsigned)p[2] << 16);
    return (ptr >> 16) == 0xD3u ? (ptr & 0xFFFFu) : 0u;
}

static void put(unsigned kind, unsigned value, unsigned words)
{
    Item *it;
    if (g.count == QUEUE)
        return;
    it = &g.queue[(g.head + g.count) % QUEUE];
    it->kind = (uint8_t)kind;
    it->value = (uint16_t)value;
    it->words = (uint16_t)words;
    g.count++;
}

/* command `cmd`; with arg >= 0 its argument in port 3 */
static void command(unsigned cmd, int arg)
{
    if (arg < 0)
        put(ITEM_BYTE, cmd, 0u);
    else
        put(ITEM_WORD, cmd | ((unsigned)arg << 8), 0u);
}

/* command 1 with the descriptor at `at` (checked at the open) */
static void upload(unsigned at)
{
    unsigned dest, len, src;
    if (!descriptor(g.bank, at, &dest, &len, &src))
        return;
    command(1u, -1);
    put(ITEM_WORD, dest, 0u);
    put(ITEM_WORD, len, 0u);
    put(ITEM_DATA, src, (len + 1u) / 2u);
}

/* the main CPU's step: one state of the current transfer */
static void port_step(void)
{
    PsnesSpc *s = &g.spc;
    if (g.busy) {
        if (g.waiting_ack && !(s->out[0] & 0x80u)) {
            s->in[0] = 0;
            g.busy = 0;
        }
        return;
    }
    if (g.count == 0u || !(s->out[0] & 0x80u))
        return;
    {
        Item *it = &g.queue[g.head];
        if (it->kind == ITEM_BYTE)
            s->in[2] = (uint8_t)it->value;
        else if (it->kind == ITEM_WORD) {
            s->in[2] = (uint8_t)(it->value & 0xFFu);
            s->in[3] = (uint8_t)(it->value >> 8);
        } else {
            s->in[2] = g.bank[it->value];
            s->in[3] = g.bank[it->value + 1u];
            it->value = (uint16_t)(it->value + 2u);
        }
        if (it->kind != ITEM_DATA || --it->words == 0u) {
            g.head = (g.head + 1u) % QUEUE;
            g.count--;
        }
    }
    s->in[0] = 0x80u;
    g.busy = 1;
    g.waiting_ack = 1;
}

static void sample(int16_t *left, int16_t *right)
{
    PsnesSpc *s = &g.spc;
    while (s->ahead < PSNES_SPC_SAMPLE_CYCLES) {
        s->ahead += psnes_spc_step(s);
        port_step();
    }
    s->ahead -= PSNES_SPC_SAMPLE_CYCLES;
    psnes_dsp_sample(&s->dsp, left, right);
}

void psnes_audio_close(void)
{
    if (g.bank != NULL)
        host_free(g.bank);
    memset(&g, 0, sizeof g);
}

int psnes_audio_open(const uint8_t *rom, size_t size)
{
    unsigned n, dest, len, src, at;
    size_t i;
    int16_t l, r;
    psnes_audio_close();
    if (!psnes_audio_pinned(rom, size))
        return -1;
    if (size == PSNES_AUDIO_ROM_SIZE + COPIER_HEADER)
        rom += COPIER_HEADER;
    g.bank = (uint8_t *)host_alloc(BANK_SIZE);
    if (g.bank == NULL)
        return -1;
    memcpy(g.bank, rom + BANK_D3, BANK_SIZE);
    /* the program: one block to 0800h, then the start block (length 0) at 0800h */
    len = le16(g.bank + PROGRAM);
    if (le16(g.bank + PROGRAM + 2u) != PROGRAM_ARAM || PROGRAM + 4u + len + 4u > BANK_SIZE ||
        le16(g.bank + PROGRAM + 4u + len) != 0u || le16(g.bank + PROGRAM + 6u + len) != PROGRAM_ARAM) {
        psnes_audio_close();
        return -1;
    }
    for (n = 0; n < BOOT_TRANSFERS; n++)
        if (!descriptor(g.bank, BOOT_DESCRIPTORS + DESCRIPTOR_SIZE * n, &dest, &len, &src)) {
            psnes_audio_close();
            return -1;
        }
    for (n = 1; n < PSNES_AUDIO_SONGS; n++) {
        at = song_descriptor(g.bank, n);
        if (at == 0u || !descriptor(g.bank, at, &dest, &len, &src) || dest != SONG_ARAM) {
            psnes_audio_close();
            return -1;
        }
    }
    len = le16(g.bank + PROGRAM);
    psnes_spc_reset(&g.spc, PROGRAM_ARAM);
    memcpy(g.spc.ram + PROGRAM_ARAM, g.bank + PROGRAM + 4u, len);
    /* the boot ROM's last transfer leaves the start address in ports 2 and 3 */
    g.spc.in[2] = (uint8_t)(PROGRAM_ARAM & 0xFFu);
    g.spc.in[3] = (uint8_t)(PROGRAM_ARAM >> 8);
    for (n = 0; n < BOOT_TRANSFERS; n++)
        upload(BOOT_DESCRIPTORS + DESCRIPTOR_SIZE * n);
    command(7u, -1);
    command(8u, 0xFF);
    g.open = 1;
    /* the start runs to its last transfer (a few seconds of the sound CPU at most) */
    for (i = 0; i < 8u * PSNES_AUDIO_RATE && (g.count > 0u || g.busy); i++)
        sample(&l, &r);
    if (g.count > 0u || g.busy) {
        psnes_audio_close();
        return -1;
    }
    return 0;
}

int psnes_audio_ready(void)
{
    return g.open;
}

/* the Win16 sound ids 33..44 (21h..2Ch) as the SNES game's requests (record 4): the triumph the city jingle (song
 * 37), the loss the era screens' lament (song 3), the human's combat wins the attack effects of the weaker (11) and
 * the stronger (13) units, the losses the explosion (8), the air attack's win effect 14 and the nuclear explosion
 * effect 9; the audience, the newspaper, the beep and the city view have no SNES call */
static const short g_late[12] = {
    -1, PSNES_AUDIO_SONG(37), PSNES_AUDIO_SONG(3), -1, -1, PSNES_AUDIO_EFFECT(11), PSNES_AUDIO_EFFECT(8),
    PSNES_AUDIO_EFFECT(13), PSNES_AUDIO_EFFECT(8), PSNES_AUDIO_EFFECT(9), PSNES_AUDIO_EFFECT(14), -1
};

/* the leader's tune of the Win16 civilization whose (alternative) theme id is id: the SNES diplomacy's table
 * (D0:E3C0, songs 14..27 for the civilizations 1..14) */
static int leader(int id, const int ids[PSNES_AUDIO_CIVS])
{
    unsigned c;
    for (c = 1u; c <= 14u; c++) {
        if (ids[c] == id)
            return PSNES_AUDIO_SONG(13 + (int)c);
    }
    return -1;
}

int psnes_audio_map(int id, const int theme[PSNES_AUDIO_CIVS], const int alt[PSNES_AUDIO_CIVS])
{
    switch (id) {
    case 0:                     /* the requests cleared */
    case 1:                     /* the end of a sequence */
        return PSNES_AUDIO_STOP;
    case 3:                     /* the intro (C1:B305) */
        return PSNES_AUDIO_SONG(7);
    case 4:                     /* the world's creation: the new game's song (C1:0DBC, C1:0EC7) */
        return PSNES_AUDIO_SONG(2);
    default:
        break;
    }
    if (id >= 5 && id <= 18)
        return theme != NULL ? leader(id, theme) : -1;
    if (id >= 19 && id <= 32)
        return alt != NULL ? leader(id, alt) : -1;
    if (id >= 33 && id <= 44)
        return g_late[id - 33];
    return -1;                  /* 2 (the playing query), 45 and the others */
}

void psnes_audio_event(int request)
{
    int n = request & 0xFF;
    if (!g.open)
        return;
    switch (request & ~0xFF) {
    case 0x100:
        if (n < 1 || n >= PSNES_AUDIO_SONGS)
            return;
        if (n != g.loaded)
            upload(song_descriptor(g.bank, (unsigned)n));
        g.loaded = n;
        command(3u, 1);
        break;
    case 0x200:
        if (n < PSNES_AUDIO_EFFECTS)
            command(4u, n);
        break;
    case PSNES_AUDIO_STOP:
        if (n == 0)
            command(7u, -1);
        break;
    default:
        break;
    }
}

size_t psnes_audio_render(int16_t *pcm, size_t frames)
{
    size_t i;
    int16_t l, r;
    if (!g.open) {
        memset(pcm, 0, frames * sizeof *pcm);
        return frames;
    }
    for (i = 0; i < frames; i++) {
        sample(&l, &r);
        pcm[i] = (int16_t)(((int)l + (int)r) / 2);
    }
    return frames;
}

uint8_t psnes_audio_ram(unsigned addr)
{
    return g.open ? g.spc.ram[addr & 0xFFFFu] : 0;
}

uint8_t psnes_audio_dsp(unsigned addr)
{
    return g.open ? psnes_dsp_read(&g.spc.dsp, addr) : 0;
}

size_t psnes_audio_pending(void)
{
    return g.count + (size_t)g.busy;
}
