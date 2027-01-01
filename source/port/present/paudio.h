/*
 * paudio.h - the audio sources and the game's sound events (OPT-AUDIO-CORE-01..04, docs/audio-core-record.md).
 *
 * Audio has its own identities. An audio source is not a presentation profile (present.h PRESENT_PROFILE_*) and
 * not a source location (host_win32.h options sources); the Options dialog maps its rows to sources by table.
 * Graphics never choose the audio, nor audio the graphics.
 *
 * Sources: Windows, the game's own WAV files, always there; Custom, the player's pack of the 24 names (extension
 * AMS); the eight others are the Options rows of sources without a player yet ("Not available yet"). The setting
 * audio_source holds the key of the player's choice. Builds before it wrote alt_sounds only, so an absent
 * audio_source reads the old key: "0" Windows, anything else (or no key) Custom.
 *
 * Events: the 24 wave files of the Windows game's folder. The game asks for one by name (sndPlaySound); 23 of them
 * are the sounds of PlaySoundEffect (1150:00C9, after its remap) by sound id. s_nuke.wav is one of the 24 (the
 * AMS list) that no code of the game plays.
 *
 * Pure C, no host: the Windows and the macOS hosts share it.
 */
#ifndef PAUDIO_H
#define PAUDIO_H

#include <wchar.h>

enum {
    PAUDIO_WINDOWS = 0,
    PAUDIO_DOS_IBM,
    PAUDIO_DOS_TANDY,
    PAUDIO_DOS_ADLIB,                  /* AdLib / Sound Blaster */
    PAUDIO_DOS_MT32,
    PAUDIO_AMIGA,
    PAUDIO_ATARI_ST,
    PAUDIO_SNES,
    PAUDIO_PC98,
    PAUDIO_CUSTOM,
    PAUDIO_SOURCES
};

#define PAUDIO_EVENTS 24

/* A source's readiness, separate facts: BUILT, this build has its player; MEDIA, its files are loaded in this run.
 * Windows is both always. A source plays only with both. */
enum { PAUDIO_BUILT = 1, PAUDIO_MEDIA = 2, PAUDIO_READY = 3 };

/* The value of audio_source for a source, wide as the settings: windows, dos-ibm, dos-tandy, dos-adlib-sb, dos-mt32,
 * amiga, atari-st, snes, pc98 or custom; NULL outside 0..PAUDIO_SOURCES-1. */
const wchar_t *paudio_key(int source);

/* The source of an audio_source value (exact, lower case), or -1 for NULL or an unknown value. */
int paudio_source_of(const wchar_t *key);

/* The player's choice from the settings: audio_source when it names a source; absent, the old alt_sounds ("0"
 * Windows, else Custom).  An unknown audio_source gives -1: the choice is kept in the file (it is written only
 * after a choice in the run) and Windows plays (paudio_effective). */
int paudio_intent(const wchar_t *audio_source, const wchar_t *alt_sounds);

/* The source that plays: the intent when it is ready (ready[source] has PAUDIO_READY), else Windows. */
int paudio_effective(int intent, const int ready[PAUDIO_SOURCES]);

/* Event e's file name (lower case, "airnuke.wav" ... "wintune.wav", the order of the AMS list), NULL outside 0..23. */
const char *paudio_event_name(int e);

/* The event of a file name: its last path component ('\\', '/' or ':' before it) equal to one of the 24 ignoring
 * ASCII case; -1 otherwise (NULL included). */
int paudio_event_of(const char *path);

/* The sound id PlaySoundEffect plays event e for (GetSoundEffectFileName's case less 0x80; after the remap of
 * g_soundIdRemap), or -1: s_nuke.wav, or e outside 0..23. */
int paudio_event_sound_id(int e);

#endif /* PAUDIO_H */
