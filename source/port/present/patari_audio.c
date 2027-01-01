/*
 * patari_audio.c - the Atari ST audio source (patari_audio.h, docs/atari-audio-record.md 2 and 5): GAME.PRG's copy,
 * the map of the Win16 sound ids and the stream.
 */
#include "patari_audio.h"

#include <string.h>
#include "host.h"
#include "patari_music.h"

/* the release's GAME.PRG: a DRI program, its header 28 bytes, then the text, the data and the symbols */
#define PRG_HEADER 28u
#define PRG_TEXT 0x6001Cu
#define PRG_DATA 0x6E08u
#define PRG_IMAGE (PRG_TEXT + PRG_DATA)
#define PRG_MAX (1u << 20)
#define SYMBOL_SIZE 14u
/* the ticks of a vertical blank */
#define VBL_TICKS ((uint64_t)PATARI_MUSIC_VBL_CYCLES * PATARI_YM_TICKS_PER_CYCLE)

/* the Win16 sound ids 33..44 (21h..2Ch) as the Atari game's calls at the same places (record 2): 21h, 22h, 24h,
 * 25h the tune request 0; 23h the sad tune; the combats' 12h..15h and 17h; the nuclear explosion 16h; the city view
 * 18h */
static const signed char g_late[12] = {0, 0, 0x0E, 0, 0, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18};

static struct {
    int open;
    uint8_t *mem;               /* the text and data at PATARI_MUSIC_BASE */
    PatariYm ym;
    PatariMusic music;
    uint64_t vbl;               /* ticks to the next vertical blank */
} g;

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* the symbol `name` (at most 8 characters) of the program's table has the text offset `value` */
static int symbol(const uint8_t *prg, uint32_t size, const char *name, uint32_t value)
{
    uint32_t table = PRG_HEADER + PRG_IMAGE, count = be32(prg + 14u), i;
    size_t n = strlen(name);
    if (count > size - table) return 0;
    for (i = 0u; i + SYMBOL_SIZE <= count; i += SYMBOL_SIZE) {
        const uint8_t *e = prg + table + i;
        if (memcmp(e, name, n) == 0 && (n == 8u || e[n] == 0u)) return be32(e + 10u) == value;
    }
    return 0;
}

static int edition(const uint8_t *prg, uint32_t size)
{
    return size >= PRG_HEADER + PRG_IMAGE && prg[0] == 0x60u && prg[1] == 0x1Au && be32(prg + 2u) == PRG_TEXT &&
           be32(prg + 6u) == PRG_DATA &&
           symbol(prg, size, "_DOSOUND", 0x696DCu - PATARI_MUSIC_BASE) &&
           symbol(prg, size, "MUSIC", 0x6974Cu - PATARI_MUSIC_BASE) &&
           symbol(prg, size, "_MUSIC_F", 0x6971Cu - PATARI_MUSIC_BASE);
}

int patari_audio_ready(void)
{
    return g.open;
}

void patari_audio_close(void)
{
    host_free(g.mem);
    memset(&g, 0, sizeof g);
}

int patari_audio_open(PatariRead read, void *ctx)
{
    uint8_t *prg;
    int size;
    patari_audio_close();
    if (read == NULL) return -1;
    size = read(ctx, "game.prg", NULL, 0u);
    if (size <= 0 || (uint32_t)size > PRG_MAX) return -1;
    prg = (uint8_t *)host_alloc((size_t)size);
    if (read(ctx, "game.prg", prg, (uint32_t)size) != size || !edition(prg, (uint32_t)size)) {
        host_free(prg);
        return -1;
    }
    /* the driver's range and the civilizations' records have no relocation: the file's bytes are the program's */
    g.mem = (uint8_t *)host_alloc(PRG_IMAGE);
    memcpy(g.mem, prg + PRG_HEADER, PRG_IMAGE);
    host_free(prg);
    patari_ym_reset(&g.ym);
    patari_music_init(&g.music, g.mem, PRG_IMAGE, &g.ym);
    if (g.music.mem == NULL) {              /* a build without the driver (recomp/editions/patari_music_none.c) */
        patari_audio_close();
        return -1;
    }
    g.vbl = VBL_TICKS;
    g.open = 1;
    return 0;
}

uint8_t patari_audio_byte(uint32_t address)
{
    return g.open ? patari_music_byte(&g.music, address) : 0u;
}

/* the word at +36h (theme) or +38h (alternative) of the Atari record of the civilization whose Win16 id is id */
static int leader(int id, const int ids[PATARI_AUDIO_CIVS], uint32_t field)
{
    unsigned c;
    if (!g.open) return -1;
    for (c = 0u; c < PATARI_AUDIO_CIVS; c++) {
        if (ids[c] == id) {
            uint32_t a = PATARI_MUSIC_CIVS + 0x3Au * c + field;
            return (int)(((unsigned)patari_music_byte(&g.music, a) << 8) | patari_music_byte(&g.music, a + 1u));
        }
    }
    return -1;
}

int patari_audio_map(int id, uint32_t ra, const int theme[PATARI_AUDIO_CIVS], const int alt[PATARI_AUDIO_CIVS])
{
    if (ra == PATARI_AUDIO_RA_REPLAY) return -1;
    if (id == 0x22 && ra == PATARI_AUDIO_RA_ARRIVAL) return -1;
    switch (id) {
    case 0: return 0x19;        /* the requests cleared */
    case 1: return 0x1A;        /* the end of a sequence: the fade */
    case 3: return 1;           /* the title */
    case 4: return 0x11;        /* _MapMessage's tune */
    default: break;
    }
    if (id >= 5 && id <= 18) return leader(id, theme, 0x36u);
    if (id >= 19 && id <= 32) return leader(id, alt, 0x38u);
    if (id >= 33 && id <= 44) return g_late[id - 33];
    return -1;                  /* 2 (the playing query), 45 and the others */
}

void patari_audio_event(int id)
{
    if (g.open && id >= 0) patari_music_dosound(&g.music, (unsigned)id);
}

size_t patari_audio_render(int16_t *pcm, size_t frames)
{
    size_t n = 0u;
    if (!g.open) {
        memset(pcm, 0, frames * sizeof *pcm);
        return frames;
    }
    while (n < frames) {
        uint64_t room = (uint64_t)(frames - n) * PATARI_YM_TICKS_PER_SAMPLE - g.ym.pos;
        if (g.vbl > room) {
            n += patari_ym_run(&g.ym, room, pcm + n, frames - n);
            g.vbl -= room;
            break;
        }
        n += patari_ym_run(&g.ym, g.vbl, pcm + n, frames - n);
        patari_music_vbl(&g.music);
        g.vbl = VBL_TICKS;
    }
    while (n < frames) pcm[n++] = 0;    /* not reached: the runs fill the frames */
    return frames;
}
