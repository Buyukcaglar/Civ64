/*
 * psnes_audio.h - the SNES audio source (OPT-AUDIO-SNES-02..05, docs/snes-audio-record.md 5): the game's sound
 * program and data from the SNES cartridge (psnes_spc.h, psnes_dsp.h), driven as the SNES game drives it through
 * the four ports, played by the Win16 game's sound ids mapped to the SNES game's songs and effects, rendered as a
 * stream.
 *
 * The host plays it as it plays the other sources: it pulls 16-bit mono PCM at PSNES_AUDIO_RATE with
 * psnes_audio_render and gives it the SNES request of each of the game's sounds (psnes_audio_map of the core's
 * PlaySoundEffect, after the core's gates) with psnes_audio_event; it serialises the two. One source a run.
 * Portable C.
 */
#ifndef CIV_PSNES_AUDIO_H
#define CIV_PSNES_AUDIO_H
#include <stddef.h>
#include <stdint.h>
#include "psnes_dsp.h"                  /* PSNES_DSP_RATE */

#define PSNES_AUDIO_RATE PSNES_DSP_RATE /* the output's samples a second (16-bit mono: left and right averaged) */
/* the USA cartridge, Sid Meier's Civilization (SNES), as a ROM image without a copier header */
#define PSNES_AUDIO_ROM_SIZE 1572864u
#define PSNES_AUDIO_ROM_SHA256 "de2d5a952096c5f50368b9270d342aa6e7a39007ffbec27117e182e30ef4cf32"
#define PSNES_AUDIO_SONGS 38            /* the song table's entries (0 none) */
#define PSNES_AUDIO_EFFECTS 21          /* the effect table's entries */

/* requests: a song (1..37) or an effect (0..20) of the SNES game, or the stop */
#define PSNES_AUDIO_SONG(n) (0x100 | (n))
#define PSNES_AUDIO_EFFECT(n) (0x200 | (n))
#define PSNES_AUDIO_STOP 0x300

/* the Win16 game's civilizations (as patari_audio.h): their theme ids (5..18) and alternative theme ids (19..32)
 * name the leaders' tunes */
#define PSNES_AUDIO_CIVS 16u

/* The image is the pinned cartridge: its size (PSNES_AUDIO_ROM_SIZE, or 512 more with a copier header first) and
 * its SHA-256: 1, else 0. */
int psnes_audio_pinned(const uint8_t *rom, size_t size);
/* Checks the image (psnes_audio_pinned) and the sound data it reads (bank D3: the program, the boot transfers, the
 * song table and the songs), keeps a copy of that bank, loads the program and runs the SNES game's start: the five
 * boot transfers, the stop and the fade-in (commands 7 and 8). 0, or -1 (the source stays closed). Closes an open
 * source first. */
int psnes_audio_open(const uint8_t *rom, size_t size);
void psnes_audio_close(void);
int psnes_audio_ready(void);
/* The SNES request for the Win16 sound id `id`, the Win16 civilizations' theme and alternative theme ids given: a
 * PSNES_AUDIO_* request, or -1 (none). */
int psnes_audio_map(int id, const int theme[PSNES_AUDIO_CIVS], const int alt[PSNES_AUDIO_CIVS]);
/* Queues the request's commands to the sound program (a song: its transfer when it is not the one loaded, then
 * command 3 with 1; an effect: command 4; the stop: command 7); nothing for -1, any other value or without the
 * open source. */
void psnes_audio_event(int request);
/* The next `frames` samples (the sound CPU, its DSP and the ports' transfers run with them); silence while closed.
 * Returns frames. */
size_t psnes_audio_render(int16_t *pcm, size_t frames);
/* A byte of the sound RAM (tests): 0 without the open source. */
uint8_t psnes_audio_ram(unsigned addr);
/* The DSP register addr (tests): 0 without the open source. */
uint8_t psnes_audio_dsp(unsigned addr);
/* The transfers still queued (tests). */
size_t psnes_audio_pending(void);
#endif
