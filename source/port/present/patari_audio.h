/*
 * patari_audio.h - the Atari ST audio source (OPT-AUDIO-ATARI-02..05, docs/atari-audio-record.md 5): the sound
 * driver of GAME.PRG (patari_music.h) on the YM2149F (patari_ym.h), played by the Win16 game's sound ids mapped to
 * the Atari game's _DoSound calls, rendered as a stream.
 *
 * The host plays it as it plays the other sources: it pulls 16-bit mono PCM at PATARI_YM_RATE with
 * patari_audio_render and gives it the Atari id of each of the game's sounds (patari_audio_map of the core's
 * PlaySoundEffect, after the core's gates) with patari_audio_event; it serialises the two.  One source a run.
 * Portable C.
 */
#ifndef CIV_PATARI_AUDIO_H
#define CIV_PATARI_AUDIO_H
#include <stddef.h>
#include <stdint.h>
#include "patari.h"                     /* PatariRead */
#include "patari_ym.h"                  /* PATARI_YM_RATE */

/* the Win16 game's civilizations (g_civAttributes, 1420:1CA0: 16 records of 0Ah bytes), whose theme ids
 * (+8, 5..18) and alternative theme ids (+6, 19..32) name the leaders' tunes */
#define PATARI_AUDIO_WIN16_CIVS 0x14201CA0u
#define PATARI_AUDIO_WIN16_CIV_SIZE 10u
#define PATARI_AUDIO_WIN16_THEME 8u
#define PATARI_AUDIO_WIN16_ALT 6u
#define PATARI_AUDIO_CIVS 16u
/* the return addresses of the two Win16 calls the Atari game has no call for */
#define PATARI_AUDIO_RA_REPLAY 0x1180015Au      /* RunReplayMenu */
#define PATARI_AUDIO_RA_ARRIVAL 0x11D80689u     /* ShowSpaceshipArrival's 22h */

/* Reads GAME.PRG with `read` (only while it opens), checks its edition (the release's text and data sizes and the
 * driver's symbols) and starts the driver on a copy of its text and data: 0, or -1 (missing, unreadable or
 * different: the source stays closed).  Closes an open source first. */
int patari_audio_open(PatariRead read, void *ctx);
void patari_audio_close(void);
int patari_audio_ready(void);
/* The Atari game's _DoSound id for the Win16 sound id `id` of the call returning to `ra` (SSSS:OOOO), the Win16
 * civilizations' theme and alternative theme ids given: 0..1Ah, or -1 (no Atari call).  A leader's tune is the
 * Atari civilization record's of the civilization with that theme: -1 without the open source. */
int patari_audio_map(int id, uint32_t ra, const int theme[PATARI_AUDIO_CIVS], const int alt[PATARI_AUDIO_CIVS]);
/* _DoSound(id) for id >= 0; nothing for -1 or without the open source. */
void patari_audio_event(int id);
/* A byte of the driver's copy at its analysis address (tests): 0 outside it or without the open source. */
uint8_t patari_audio_byte(uint32_t address);
/* The next `frames` samples (the vertical blanks and the chip run with them); silence while closed.  Returns
 * frames. */
size_t patari_audio_render(int16_t *pcm, size_t frames);
#endif
