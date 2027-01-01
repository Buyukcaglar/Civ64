/*
 * pdos_audio.h - the sound of the DOS audio sources (OPT-AUDIO-IBM-04, OPT-AUDIO-TANDY-04, OPT-AUDIO-ADLIB-04,
 * OPT-AUDIO-MT32-04): dos-ibm, the pinned ISOUND.CVL on the PC speaker (docs/dos-audio-ibm-record.md 6), dos-tandy,
 * the pinned TSOUND.CVL on the Tandy chip (docs/dos-audio-tandy-record.md), dos-adlib-sb, the pinned ASOUND.CVL on an
 * AdLib card (docs/dos-audio-adlib-record.md), and dos-mt32, the pinned RSOUND.CVL on an MPU-401 driving an MT-32
 * (docs/dos-audio-mt32-record.md 9), each driver run by pdos_snd.h, and the game's sound events read at the
 * PlaySoundEffect probe.  OPT-AUDIO-PC98-04: pc98, the PC-98 game's pinned YSOUND.CVL on the PC-9801-26's YM2203
 * (docs/pc98-audio-record.md 6), the same machine on the PC-98 clock, its file given by the host from the PC-98
 * source (GameData's Civ-PC98.zip), not read from the DOS source.
 *
 * The host plays a driver as a stream: it pulls PCM with pdos_audio_render and gives the events pdos_audio_sound_id
 * finds to pdos_audio_event; it serialises the two (they may run on different threads).  The drivers are
 * independent: each has its own machine and clock.  Portable C.
 */
#ifndef PDOS_AUDIO_H
#define PDOS_AUDIO_H

#include <stddef.h>
#include <stdint.h>

struct ObsProbe;                        /* observe.h */

#define PDOS_AUDIO_RATE 44100u          /* the PCM's samples a second (16-bit mono) */

/* the drivers: the DOS source's (PDOS_AUDIO_DRIVERS of them) ISOUND.CVL on the speaker, TSOUND.CVL on the Tandy
 * chip, ASOUND.CVL on the AdLib card, RSOUND.CVL on the MPU-401; then the PC-98 game's YSOUND.CVL on the YM2203 */
enum { PDOS_AUDIO_IBM = 0, PDOS_AUDIO_TANDY, PDOS_AUDIO_ADLIB, PDOS_AUDIO_MT32, PDOS_AUDIO_DRIVERS,
       PDOS_AUDIO_PC98 = PDOS_AUDIO_DRIVERS, PDOS_AUDIO_ALL };

/* the PC-98 game's YSOUND.CVL (its disks 1 and 5 hold the same file; docs/pc98-audio-record.md 1) */
#define PDOS_AUDIO_PC98_FILE "YSOUND.CVL"
#define PDOS_AUDIO_PC98_SIZE 32086u
#define PDOS_AUDIO_PC98_SHA256 "65c39f54698e69e4a4fafe010e4ea4b9f3dad770611735b96ea9435c2d10ac66"

/* OPT-AUDIO-MT32-04: the MT-32 that PDOS_AUDIO_MT32's MIDI bytes play on, a synthesizer outside the DOS machine (the
 * host's: res/mt32_synth.h over GameData's MT32-ROMs.zip; present/dos includes no other layer).  open: one at the
 * output rate, or NULL; midi: one byte, played at the output the synthesizer has rendered so far; render: its next
 * frames, mono. */
typedef struct PdosAudioSynth {
    void *(*open)(uint32_t rate);
    void (*close)(void *syn);
    void (*midi)(void *syn, uint8_t b);
    void (*render)(void *syn, int16_t *pcm, size_t frames);
} PdosAudioSynth;

/* The synthesizer of PDOS_AUDIO_MT32 (copied; NULL: none, so that driver does not open).  Closes the driver when
 * it is open (its synthesizer was the old one's). */
void pdos_audio_set_synth(const PdosAudioSynth *syn);

/* Reads the driver's file from the DOS source (host_dos_read: before the emulation starts), checks its pin (size
 * and SHA-256, tests/dos-files.txt "snd") and starts it at `rate`: 0, or -1 (another driver index, no DOS source,
 * the file missing, unreadable or different, the driver refused; PDOS_AUDIO_MT32: no synthesizer, or it did not
 * open; PDOS_AUDIO_PC98: always, pdos_audio_open_pc98 opens it); -1 leaves that driver closed.  PDOS_AUDIO_MT32
 * opens its synthesizer after the driver's S#0, whose setup bytes reach it as the rendering reaches their clocks;
 * closing closes both. */
int pdos_audio_open(int driver, uint32_t rate);

/* PDOS_AUDIO_PC98 from the PC-98 source's YSOUND.CVL (`size` bytes, copied; the host read them before the stream
 * starts): its pin checked, then the driver started on the YM2203 at `rate`: 0, or -1 (another file, the driver
 * refused, a bad rate), which leaves it closed. */
int pdos_audio_open_pc98(const uint8_t *cvl, size_t size, uint32_t rate);

/* 1 when the bytes are the pinned YSOUND.CVL (its size and SHA-256), else 0 */
int pdos_audio_pc98_pinned(const uint8_t *cvl, size_t size);
void pdos_audio_close(int driver);
int pdos_audio_ready(int driver);

/* The sound id the core's PlaySoundEffect (1150:00C9) plays at probe p, its entry, after the core's own gates read
 * there (record 6): -1 when g_soundEnabled is 0; ids 0 and 1 (the stop) always; another id only while bit 10h of
 * g_gameOptions is set.  -1 for any other probe and without the observer. */
int pdos_audio_sound_id(const struct ObsProbe *p);

/* The game's "start tune id" (the driver's S#1(id)) for ids 0..44 (every driver's table, YSOUND's too); any other
 * id is ignored, as no DOS or PC-98 caller passes one.  Nothing without the open driver. */
void pdos_audio_event(int driver, int id);

/* The driver's next `frames` samples (its clock runs with them); without the open driver, silence.  Returns
 * frames.  PDOS_AUDIO_MT32's are the synthesizer's: each MIDI byte is given at the output frame its PIT clock falls
 * in, the synthesizer rendered up to that frame first. */
size_t pdos_audio_render(int driver, int16_t *pcm, size_t frames);

#endif /* PDOS_AUDIO_H */
