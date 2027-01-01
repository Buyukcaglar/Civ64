/*
 * paudio.c - the audio sources and the game's sound events (paudio.h).
 */
#include <stddef.h>
#include <string.h>

#include "paudio.h"

static const wchar_t *const g_keys[PAUDIO_SOURCES] = {L"windows",  L"dos-ibm",  L"dos-tandy", L"dos-adlib-sb",
                                                      L"dos-mt32", L"amiga",    L"atari-st",  L"snes",
                                                      L"pc98",     L"custom"};

/* the AMS list's order (host_win32.c g_alt_names keeps the same) */
static const char *const g_events[PAUDIO_EVENTS] = {
    "airnuke.wav", "alex.wav", "cannon.wav", "ceas.wav",  "eliz.wav",   "fred.wav",     "gand.wav",   "geng.wav",
    "hama.wav",    "linc.wav", "lose2.wav",  "mao.wav",   "mont.wav",   "napo.wav",     "opening.wav", "rams.wav",
    "shak.wav",    "stal.wav", "s_beep.wav", "s_land.wav", "s_nuke.wav", "they_die.wav", "we_die.wav", "wintune.wav"};

/* GetSoundEffectFileName's jump table (1150:0266, docs/verify/seg041_1140.md): the case less 0x80 for each event */
static const signed char g_ids[PAUDIO_EVENTS] = {
    0x2A, 0x0C, 0x2B, 0x0A, 0x0D, 0x12, 0x11, 0x10, /* airnuke alex cannon ceas eliz fred gand geng */
    0x0E, 0x05, 0x23, 0x0F, 0x06, 0x09, 0x03, 0x07, /* hama linc lose2 mao mont napo opening rams */
    0x08, 0x0B, 0x25, 0x28, -1,   0x26, 0x27, 0x22  /* shak stal s_beep s_land s_nuke they_die we_die wintune */
};

const wchar_t *paudio_key(int source)
{
    return source >= 0 && source < PAUDIO_SOURCES ? g_keys[source] : NULL;
}

int paudio_source_of(const wchar_t *key)
{
    int i;
    for (i = 0; key != NULL && i < PAUDIO_SOURCES; i++) {
        if (wcscmp(key, g_keys[i]) == 0) {
            return i;
        }
    }
    return -1;
}

int paudio_intent(const wchar_t *audio_source, const wchar_t *alt_sounds)
{
    if (audio_source != NULL) {
        return paudio_source_of(audio_source);
    }
    return alt_sounds != NULL && wcscmp(alt_sounds, L"0") == 0 ? PAUDIO_WINDOWS : PAUDIO_CUSTOM;
}

int paudio_effective(int intent, const int ready[PAUDIO_SOURCES])
{
    if (intent >= 0 && intent < PAUDIO_SOURCES && (ready[intent] & PAUDIO_READY) == PAUDIO_READY) {
        return intent;
    }
    return PAUDIO_WINDOWS;
}

const char *paudio_event_name(int e)
{
    return e >= 0 && e < PAUDIO_EVENTS ? g_events[e] : NULL;
}

int paudio_event_of(const char *path)
{
    const char *base = path;
    const char *q;
    int i;
    if (path == NULL) {
        return -1;
    }
    for (q = path; *q != '\0'; q++) {
        if (*q == '\\' || *q == '/' || *q == ':') {
            base = q + 1;
        }
    }
    for (i = 0; i < PAUDIO_EVENTS; i++) {
        const char *a = g_events[i];
        const char *b = base;
        while (*a != '\0' && *b != '\0' && (*a == *b || (*b >= 'A' && *b <= 'Z' && *a == (char)(*b - 'A' + 'a')))) {
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0') {
            return i;
        }
    }
    return -1;
}

int paudio_event_sound_id(int e)
{
    return e >= 0 && e < PAUDIO_EVENTS ? (int)g_ids[e] : -1;
}
