/* pamiga_tunes.h - the Amiga sound source's files (docs/amiga-audio-record.md 1): the 23 MED modules that the game's
 * sound table (hunk 110 of `game`, B914E) names, as the release names them (lower case; AmigaDOS ignores case) and
 * their unpacked sizes.  gen/gamedata.py packs them into Civ-Amiga.zip; present/pamiga_audio.c reads them.  The
 * release's cele2 has no entry in the table and funkeeee (id 45) no file.  Metadata only; originals remain external. */
#ifndef CIV_PAMIGA_TUNES_H
#define CIV_PAMIGA_TUNES_H
typedef struct PamigaTuneFile {
    const char *name;
    unsigned unpacked_size;
} PamigaTuneFile;
static const PamigaTuneFile pamiga_tune_files[] = {
    {"title", 17050u},
    {"evoltn", 16752u},
    {"lincoln", 6994u},
    {"monty", 6218u},
    {"ramses", 3558u},
    {"shaka", 8046u},
    {"napoleon", 6032u},
    {"ceasar", 17766u},
    {"stalin", 6298u},
    {"alexander", 16714u},
    {"elizabeth", 9922u},
    {"hamarabi", 5732u},
    {"mao", 3174u},
    {"ghengis", 4890u},
    {"ghandi", 16624u},
    {"saladin", 11192u},
    {"war", 13528u},
    {"winspace", 7000u},
    {"sadorch", 5368u},
    {"sword", 2490u},
    {"explode", 4224u},
    {"nuke", 14006u},
    {"building", 9100u},
};
#define PAMIGA_TUNE_COUNT (sizeof pamiga_tune_files / sizeof pamiga_tune_files[0])
#endif
