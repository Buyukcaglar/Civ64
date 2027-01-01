/*
 * pamiga_audio.h - the Amiga audio source (OPT-AUDIO-AMIGA-02..05, docs/amiga-audio-record.md 5): the game's MED
 * modules (pamiga_tunes.h) read from the Amiga source, the sound entry of hunk 109 (B80A8) by the game's sound ids,
 * and the player of hunk 111 (pamiga_med.h) on Paula, rendered as a stream.
 *
 * The host plays it as it plays the DOS sources: it pulls 16-bit mono PCM at PAMIGA_PAULA_RATE with
 * pamiga_audio_render and gives it the game's sound ids (the core's PlaySoundEffect, after the core's gates) with
 * pamiga_audio_event; it serialises the two.  One source a run.  Portable C.
 */
#ifndef CIV_PAMIGA_AUDIO_H
#define CIV_PAMIGA_AUDIO_H
#include <stddef.h>
#include <stdint.h>
#include "pamiga_assets.h"
#include "pamiga_paula.h"               /* PAMIGA_PAULA_RATE */

/* Reads every module of pamiga_tunes.h with `read` (only while it opens), unpacks it (RNC1 or plain), checks its
 * size and structure (pamiga_med_check) and starts the player: 0, or -1 (a file missing, unreadable or different:
 * the source stays closed).  Closes an open source first. */
int pamiga_audio_open(PamigaRead read, void *ctx);
void pamiga_audio_close(void);
int pamiga_audio_ready(void);
/* The glue's B80A8 for id: 0 and 1 stop; 2 (the playing query) nothing; 3..45 stop, then the module of the table
 * when it names one (37 none, 45 funkeeee: no file) from its first position; any other id nothing.  Nothing without
 * the open source. */
void pamiga_audio_event(int id);
/* The index in pamiga_tune_files of the module id plays, -1 none (tests). */
int pamiga_audio_tune(int id);
/* BABC6: 2 while a module plays, else 0 (tests). */
int pamiga_audio_state(void);
/* The next `frames` samples (the timer and the channels run with them); silence while closed.  Returns frames. */
size_t pamiga_audio_render(int16_t *pcm, size_t frames);
#endif
