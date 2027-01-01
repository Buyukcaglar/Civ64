/*
 * patari_music.h - the Atari game's sound driver (OPT-AUDIO-ATARI-02/03, docs/atari-audio-record.md 3): _DOSOUND
 * (696DC) and the vertical-blank routine MUSIC (6974C) of GAME.PRG, translated instruction by instruction.
 *
 * The driver keeps all its state in its own block of the program (695D4..696DB: the requests, the speeds, the
 * fade, the noise sweep, the mixer and four channel structures of 3Ah bytes) and reads its tunes, instruments,
 * arpeggios, effects and periods from the program's data by their addresses.  So the translation runs on a copy of
 * the program's text and data at its analysis addresses (0x10000 + the image offset, as gen/atarist/program.py
 * projects it; the driver's range has no relocation): `mem`, `size` bytes, written only inside the block.  A read
 * outside the copy gives 0.
 *
 * Each call of patari_music_vbl is one vertical blank: MUSIC's work, ending with its writes of the chip's registers
 * 0..10, 7 and 6 to `ym`.  Portable C.
 */
#ifndef CIV_PATARI_MUSIC_H
#define CIV_PATARI_MUSIC_H
#include <stddef.h>
#include <stdint.h>
#include "patari_ym.h"
#define PATARI_MUSIC_BASE 0x10000u      /* the copy's first address */
#define PATARI_MUSIC_BLOCK 0x695D4u     /* the driver's block (a5) */
#define PATARI_MUSIC_TUNES 0x6A2D8u     /* the 17 tune records; the base of the tunes' offsets */
#define PATARI_MUSIC_CIVS 0x7555Cu      /* the civilizations' records (3Ah bytes; the tunes at +36h, +38h) */
#define PATARI_MUSIC_VBL_CYCLES 160256u /* CPU cycles a vertical blank (PAL ST: 313 lines of 512) */
typedef struct PatariMusic {
    uint8_t *mem;
    uint32_t size;
    PatariYm *ym;
} PatariMusic;
/* The driver over `mem` (its block as the program holds it) writing to `ym` (not reset here). */
void patari_music_init(PatariMusic *m, uint8_t *mem, uint32_t size, PatariYm *ym);
/* _DOSOUND(id): 0..11h a tune request (0 none), 12h..18h an effect (1..7), 19h the requests cleared, 1Ah the fade,
 * others nothing; nothing while _MUSIC_FLAG is 0. */
void patari_music_dosound(PatariMusic *m, unsigned id);
/* MUSIC: one vertical blank. */
void patari_music_vbl(PatariMusic *m);
/* A byte of the copy (tests): 0 outside it. */
uint8_t patari_music_byte(const PatariMusic *m, uint32_t address);
#endif
