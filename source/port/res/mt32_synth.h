/*
 * mt32_synth.h - the Roland MT-32 synthesizer of the DOS MT-32 source (OPT-AUDIO-MT32-03; docs/dos-audio-mt32-record.md
 * 6 and 8).  The user's decision of 2026-10-29: Munt's libmt32emu 2.8.3, unmodified, compiled into civ64.exe (no
 * separate file) and used through its C interface only (third_party/README.md); its licence, the GNU LGPL 2.1, in
 * the About box.  The ROMs are mt32_roms.h's pair (GameData\MT32-ROMs.zip).
 *
 * The synthesizer receives the MIDI bytes of RSOUND.CVL's MPU-401 (pdos_snd_midi_sink) one at a time, as the MT-32's
 * MIDI IN does: the caller renders up to a byte's time, then gives the byte, which plays at that point of the
 * output.  The MPU-401's model already spaces the bytes on the MIDI line (record 7), so the library's own MIDI
 * delay is off.  The whole output comes MT32_SYNTH_DELAY frames late (silence first), which lets the library
 * render fixed lengths: the same bytes at the same positions give the same samples in any render block sizes.
 * Its output, 16-bit stereo at the caller's rate (the library's own conversion from its analogue stage), is
 * folded to mono, the mean of the two channels.  Not thread-safe: the caller serialises the calls.  A
 * resource-layer adapter beside mt32_roms.c, not a part of the DOS machine (present/dos's include rule).
 * Portable C; libmt32emu is C++.
 */
#ifndef MT32_SYNTH_H
#define MT32_SYNTH_H

#include <stddef.h>
#include <stdint.h>

#include "mt32_roms.h"

#define MT32_SYNTH_DELAY 256u           /* frames: the output's delay (5.8 ms at 44,100 Hz) */

typedef struct Mt32Synth Mt32Synth;

/* The library's version, "2.8.3" (the one compiled in) */
const char *mt32_synth_version(void);

/* An MT-32 with the control ROM 1.07 and the PCM ROM of `roms` (copied: the caller may free them), its output at
 * `rate` samples a second (8000..192000).  0 with *out set, or -1 with a sentence in err (nothing held). */
int mt32_synth_open(Mt32Synth **out, const Mt32Roms *roms, uint32_t rate, char *err, size_t n);
void mt32_synth_close(Mt32Synth *s);

/* One byte as the MIDI IN receives it, played at the output rendered so far (running status and SysEx messages
 * across calls as the MIDI stream has them) */
void mt32_synth_midi(Mt32Synth *s, uint8_t b);

/* The next `frames` samples, mono */
void mt32_synth_render(Mt32Synth *s, int16_t *pcm, size_t frames);

/* The text the MT-32's display last showed by a SysEx message (address 20 00 00), at most 20 characters; "" none */
const char *mt32_synth_lcd(const Mt32Synth *s);

/* Bytes that came after the point the library had rendered to, and so played late (0 by design) */
uint32_t mt32_synth_late(const Mt32Synth *s);

#endif /* MT32_SYNTH_H */
