/*
 * mt32_roms.h - the Roland MT-32's ROMs for the DOS MT-32 source (OPT-AUDIO-MT32-03/05; docs/dos-audio-mt32-record.md
 * 3; docs/gamedata-record.md "The Roland MT-32 ROMs").  The user's direction of 2026-10-29: the ROMs go to the
 * GameData folder as MT32-ROMs.zip (gen/gamedata.py --mt32) and the game uses them from there.  The ZIP holds
 * MT32_CONTROL.ROM, the control ROM 1.07, and MT32_PCM.ROM, the PCM ROM, each pinned by its size and SHA-256 (the
 * pair gen/gamedata.py's MT32_ROMS names).  Read in memory, never extracted.  A resource reader beside zip.c (no
 * stdio), not a part of the DOS machine (present/dos's include rule).  Portable C (DESIGN.md 1).
 */
#ifndef MT32_ROMS_H
#define MT32_ROMS_H

#include <stddef.h>
#include <stdint.h>

#define MT32_ROMS_ZIP "MT32-ROMs.zip"
#define MT32_ROMS_CONTROL "MT32_CONTROL.ROM"
#define MT32_ROMS_CONTROL_SIZE 65536u
#define MT32_ROMS_CONTROL_SHA256 "a73a06c23ed38370e58a11fb1b86f7ea4c547061a60d7aa62bae446235fd2dff"
#define MT32_ROMS_PCM "MT32_PCM.ROM"
#define MT32_ROMS_PCM_SIZE 524288u
#define MT32_ROMS_PCM_SHA256 "d9164063f293410cf33f2f64cdcea6893b44723fe41938e07ec9aef58b406238"

typedef struct Mt32Roms {
    uint8_t *control;           /* MT32_ROMS_CONTROL_SIZE bytes, host_alloc'd */
    uint8_t *pcm;               /* MT32_ROMS_PCM_SIZE bytes, host_alloc'd */
} Mt32Roms;

/* Both ROMs from the bytes of MT32-ROMs.zip: each the one entry of its name in any folder (ASCII case ignored), of
 * its pinned size and SHA-256.  0, or -1 with a sentence in err naming the archive or the ROM (nothing held). */
int mt32_roms_load(const uint8_t *zip, uint32_t size, Mt32Roms *r, char *err, size_t n);
void mt32_roms_free(Mt32Roms *r);

#endif /* MT32_ROMS_H */
