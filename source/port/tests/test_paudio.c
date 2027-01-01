/*
 * test_paudio.c - the audio sources and sound events of present/paudio.h (OPT-AUDIO-CORE-01/02,
 * docs/audio-core-record.md): the settings names, the choice read from audio_source and the old alt_sounds, the
 * source in effect, the 24 events and their sound ids (GetSoundEffectFileName's table, docs/verify/seg041_1140.md).
 *
 * Usage: test_paudio <gamedata> <outdir>   (the arguments are not used)
 */
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "../present/paudio.h"
#include "pdos_check.h"

int main(int argc, char **argv)
{
    static const wchar_t *const keys[PAUDIO_SOURCES] = {L"windows",  L"dos-ibm", L"dos-tandy", L"dos-adlib-sb",
                                                        L"dos-mt32", L"amiga",   L"atari-st",  L"snes",
                                                        L"pc98",     L"custom"};
    int ready[PAUDIO_SOURCES];
    int seen[0x30];
    int i;
    int ids = 0;
    (void)argc;
    (void)argv;
    /* the settings names, both ways */
    for (i = 0; i < PAUDIO_SOURCES; i++) {
        CHECK(paudio_key(i) != NULL && wcscmp(paudio_key(i), keys[i]) == 0 && paudio_source_of(keys[i]) == i,
              "source %d: its key and back", i);
    }
    CHECK(paudio_key(-1) == NULL && paudio_key(PAUDIO_SOURCES) == NULL, "no key outside the sources");
    CHECK(paudio_source_of(NULL) == -1 && paudio_source_of(L"") == -1 && paudio_source_of(L"Windows") == -1 &&
              paudio_source_of(L"dos-adlib") == -1 && paudio_source_of(L"customs") == -1,
          "an unknown value, another case or a prefix: no source");
    /* the choice: audio_source, else the old alt_sounds */
    CHECK(paudio_intent(NULL, NULL) == PAUDIO_CUSTOM && paudio_intent(NULL, L"1") == PAUDIO_CUSTOM &&
              paudio_intent(NULL, L"x") == PAUDIO_CUSTOM && paudio_intent(NULL, L"0") == PAUDIO_WINDOWS,
          "no audio_source: alt_sounds \"0\" Windows, absent or anything else Custom (the AMS rule)");
    CHECK(paudio_intent(L"windows", L"1") == PAUDIO_WINDOWS && paudio_intent(L"custom", L"0") == PAUDIO_CUSTOM &&
              paudio_intent(L"dos-adlib-sb", NULL) == PAUDIO_DOS_ADLIB,
          "audio_source wins over alt_sounds");
    CHECK(paudio_intent(L"future-source", L"1") == -1, "an unknown audio_source: -1 (kept in the file, Windows plays)");
    /* the source in effect */
    for (i = 0; i < PAUDIO_SOURCES; i++) {
        ready[i] = 0;
    }
    ready[PAUDIO_WINDOWS] = PAUDIO_READY;
    ready[PAUDIO_CUSTOM] = PAUDIO_BUILT;      /* built in, no pack */
    ready[PAUDIO_DOS_ADLIB] = PAUDIO_MEDIA;   /* files, no player */
    CHECK(paudio_effective(PAUDIO_CUSTOM, ready) == PAUDIO_WINDOWS &&
              paudio_effective(PAUDIO_DOS_ADLIB, ready) == PAUDIO_WINDOWS && paudio_effective(-1, ready) == PAUDIO_WINDOWS &&
              paudio_effective(PAUDIO_SOURCES, ready) == PAUDIO_WINDOWS,
          "not ready (no media, no player), unknown, outside: Windows");
    ready[PAUDIO_CUSTOM] = PAUDIO_READY;
    CHECK(paudio_effective(PAUDIO_CUSTOM, ready) == PAUDIO_CUSTOM && paudio_effective(PAUDIO_WINDOWS, ready) == PAUDIO_WINDOWS,
          "ready: the choice");
    /* the 24 events */
    CHECK(paudio_event_name(0) != NULL && strcmp(paudio_event_name(0), "airnuke.wav") == 0 &&
              paudio_event_name(23) != NULL && strcmp(paudio_event_name(23), "wintune.wav") == 0 &&
              paudio_event_name(-1) == NULL && paudio_event_name(24) == NULL,
          "the AMS list's order, airnuke.wav to wintune.wav");
    for (i = 0; i < PAUDIO_EVENTS; i++) {
        CHECK(paudio_event_of(paudio_event_name(i)) == i, "event %d by its own name", i);
    }
    CHECK(paudio_event_of("ALEX.WAV") == 1 && paudio_event_of("Sound\\They_Die.Wav") == 21 &&
              paudio_event_of("music/OPENING.wav") == 14 && paudio_event_of("C:wintune.wav") == 23,
          "any case, after a folder or a drive");
    CHECK(paudio_event_of(NULL) == -1 && paudio_event_of("alex.wa") == -1 && paudio_event_of("xalex.wav") == -1 &&
              paudio_event_of("alex.wav\\") == -1 && paudio_event_of("") == -1,
          "no event: NULL, a part of a name, a longer name, a folder");
    /* the sound ids: GetSoundEffectFileName's cases 0x83..0xAB less 0x80, each once; s_nuke.wav none */
    memset(seen, 0, sizeof seen);
    for (i = 0; i < PAUDIO_EVENTS; i++) {
        int id = paudio_event_sound_id(i);
        if (id >= 0 && id < 0x30) {
            seen[id]++;
            ids++;
        }
    }
    CHECK(ids == 23 && paudio_event_sound_id(20) == -1 && strcmp(paudio_event_name(20), "s_nuke.wav") == 0,
          "23 events have a sound id, s_nuke.wav none (%d)", ids);
    for (i = 0; i < 0x30; i++) {
        CHECK(seen[i] <= 1, "sound id 0x%02X once at most", i);
    }
    CHECK(paudio_event_sound_id(14) == 0x03 && paudio_event_sound_id(9) == 0x05 && paudio_event_sound_id(5) == 0x12 &&
              paudio_event_sound_id(23) == 0x22 && paudio_event_sound_id(10) == 0x23 && paudio_event_sound_id(18) == 0x25 &&
              paudio_event_sound_id(2) == 0x2B && paudio_event_sound_id(0) == 0x2A && paudio_event_sound_id(19) == 0x28,
          "opening 03, linc 05, fred 12, wintune 22, lose2 23, s_beep 25, cannon 2B, airnuke 2A, s_land 28");
    CHECK(paudio_event_sound_id(-1) == -1 && paudio_event_sound_id(24) == -1, "no id outside the events");
    return pdos_check_finish("test_paudio");
}
