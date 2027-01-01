/*
 * patari_music_none.c - present/patari_music.c of a build made without a copy of the Atari ST edition: the functions of
 * patari_music.h with no driver behind them, so the Atari ST sound source does not open.  To have it, give your copy to the
 * build (BUILDING.md; recomp/editions68k.py --atari).  Portable C.
 */
#include "patari_music.h"

void patari_music_init(PatariMusic *m, uint8_t *mem, uint32_t size, PatariYm *ym)
{
    (void)mem;
    (void)size;
    m->mem = NULL;              /* patari_audio_open then reports that the source is not there */
    m->size = 0u;
    m->ym = ym;
}

uint8_t patari_music_byte(const PatariMusic *m, uint32_t address)
{
    if (address < PATARI_MUSIC_BASE || address - PATARI_MUSIC_BASE >= m->size) return 0u;
    return m->mem[address - PATARI_MUSIC_BASE];
}

void patari_music_dosound(PatariMusic *m, unsigned id)
{
    (void)m;
    (void)id;
}

void patari_music_vbl(PatariMusic *m)
{
    (void)m;
}
