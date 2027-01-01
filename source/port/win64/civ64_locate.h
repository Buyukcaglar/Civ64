/*
 * civ64_locate.h - where civ64.exe finds the game's files (extension phase R; the user's requirements
 * of 2026-10-10, STATUS.md "Extension track"; design ext-X0-acceptance.md D8/D9; RUNNING.md).
 *
 * The user's direction of 2026-10-29 (docs/gamedata-record.md): the game's files are never extracted.
 * Packaged, they are the ZIP files of the folder GameData beside civ64.exe, each holding only the files civ64
 * needs (gen/gamedata.py): Civ-Windows.zip, Civ-DOS.zip, Civ-Amiga.zip, Civ-AtariST.zip and CustomMusicSfx.zip,
 * names compared ignoring ASCII case, read in memory.  GAMEDATA-61 (the user's direction of 2026-11-14): files the
 * player chooses (the start's questions, Options, "Locate DOS files...") and a location an earlier build remembered
 * (copied silently once at the start, its key then removed) are copied into GameData as that archive
 * (civ64_data_import below) and used from there; no location is remembered any more.  A folder given on the command
 * line (--data, --dos-data, --music-sfx) and an installation holding civ64.exe (Windows step 3) are read where they
 * are.  Everything the game writes goes to the save folder (civ64_save_dir), never into a source.
 * Options selections (2026-10-27) set windows_preferred/dos_preferred/music_preferred.
 * These explicitly chosen sources take priority over automatic discovery below,
 * after command-line overrides. Missing preferred media falls back to discovery.
 * Options validates and records paths without changing live data.
 * The Windows version (required), first that applies otherwise:
 *   1. --data <dir|zip>;
 *   2. GameData\Civ-Windows.zip;
 *   3. the program's folder itself when it holds civ.exe (civ64.exe in an installation of the game);
 *   4. the location remembered in civ64.cfg by an earlier build (windows_data: a folder or a ZIP; GAMEDATA-61:
 *      copied into GameData and the key removed);
 *   5. the player is asked (the Windows file dialog: civ.exe or a ZIP); a valid choice is copied into GameData.
 * The DOS version (optional, for the DOS graphics profile):
 *   1. --dos-data <dir|zip> (none: no DOS files, nothing asked);
 *   2. GameData\Civ-DOS.zip;
 *   3. the location remembered in civ64.cfg (dos_data; GAMEDATA-61: copied into GameData and the key removed);
 *   (4. until the GAMEDATA-61 fix of 2026-11-14 the player was asked unless dos_ask=never; now nothing is asked at
 *   the start but the Windows files: "on startup application shall not ask anything other than Windows version of
 *   Civilization files or archive, rest shall be configured from Options by the player themselves", the user.)
 * Extension AMS (the user's request of 2026-10-17, docs/verify/BRIEF-extras.md; docs/ext-AMS-record.md): the
 * alternative music and sound effects (optional), first that applies:
 *   1. --music-sfx <dir|zip|none> (Civ64Where.music_arg; none: no alternative sounds, nothing asked);
 *   2. GameData\CustomMusicSfx.zip (the Custom audio files of Options);
 *   3. the location remembered in civ64.cfg (music_data: a folder or a ZIP; GAMEDATA-61: copied into GameData);
 *   (4. the question until the GAMEDATA-61 fix; now Options' Custom audio files: a WAV file, its folder the source, or
 *   a ZIP.)
 * The Amiga and Atari ST graphics (civ64_main.c): --amiga-data / --atari-data <dir|zip|none>, else the remembered
 * amiga_data / atari_data (a folder or a ZIP), else GameData\Civ-Amiga.zip / GameData\Civ-AtariST.zip.
 * A source holds any number of the 24 wave files of the Windows game (hw_alt_sound_name), each in the source's top
 * folder or (a ZIP) in any one folder, names compared ignoring ASCII case; a file is used only when it is a valid
 * RIFF WAVE file (a "fmt " chunk of a known size with a format tag, and a "data" chunk).  A source without one such
 * file is not valid: --music-sfx stops civ64 with a message, steps 2..3 are skipped, a choice is refused with one
 * message.  The files are read once at the start (a change while civ64 runs is seen at the next start).
 * A candidate that is present but invalid (a damaged ZIP, no or a different civ.exe / CIV.EXE) stops
 * civ64 with a message naming it (exit code 2), except a remembered one, which is skipped, and a
 * chosen one, which is refused with one message (the Windows start question then asks again; a pick in Options or
 * Locate DOS files... ends: GAMEDATA-61 fix).
 * Extension DV (a player's report of 2026-10-23; docs/ext-DV-record.md): a DOS candidate is valid only
 * with every file the DOS asset store verifies (tests/dos-files.txt "req"; the folder of CIV.EXE in a
 * ZIP), each of its pinned size and SHA-256, so that a source accepted here opens the store; the
 * message names the first file missing or different.  Before, only CIV.EXE was checked.  A CIV.EXE
 * that is not the pinned one says "Version 475.05 is required." (the user, 2026-10-23: the pinned
 * CIV.EXE of 1992-10-13 holds the version-5 bytes of the CivFanatics FAQ's map-editor patch, E9 59 00
 * B8 32 00, and none of versions 1..4; its copy's INTRO.TXT still reads "Version 475.01").
 */
#ifndef CIV64_LOCATE_H
#define CIV64_LOCATE_H

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "civ64_cfg.h"
#include "civ64_start.h"

struct Gmod;                                   /* MOD-01: present/gmod.h */
struct GmodId;                                 /* CUSTOM-01, CUSTOM-02: present/gmodlist.h */
struct GmodList;

enum {
    CIV64_SRC_NONE = 0,
    CIV64_SRC_ARG,           /* --data / --dos-data */
    CIV64_SRC_ZIP,           /* the ZIP in GameData */
    CIV64_SRC_EXEDIR,        /* the program's own folder (Windows step 3) */
    CIV64_SRC_REMEMBERED,    /* civ64.cfg */
    CIV64_SRC_CHOSEN         /* the player's choice */
};

/* The DOS CIV.EXE the extension is pinned to (docs/dos/dos-hashes.txt; extension prompt 3). */
#define CIV64_DOS_EXE_SIZE 305030u
#define CIV64_DOS_EXE_SHA256 "22de2748e3089793644c7e501e2a95b553010ddec34a7ff42f4395cf779c9c2a"

/* The folders beside civ64.exe: the packaged game files and the saves (the user's direction of 2026-10-29). */
#define CIV64_GAMEDATA L"GameData"
#define CIV64_SAVE L"Save"

typedef struct Civ64Where {
    wchar_t exe_dir[CIV64_PATH];    /* the program's folder (a test passes another) */
    wchar_t user_root[CIV64_PATH];  /* %LOCALAPPDATA%\civ64 (empty: none, no fallback save folder) */
    int quiet;                      /* never ask (tests): Windows not found fails, DOS is skipped */
    const wchar_t *music_arg;       /* extension AMS: --music-sfx (NULL or empty: the lookup) */
} Civ64Where;

#define CIV64_AMS_SOUNDS 24         /* extension AMS: hw_alt_sound_name's names */

typedef struct Civ64Found {
    int win_src;
    wchar_t win_dir[CIV64_PATH];    /* a folder source (civ64_open_data checks it again); empty for a ZIP */
    wchar_t win_from[CIV64_PATH];   /* the ZIP or folder */
    uint8_t *win_zip;               /* a ZIP's bytes (malloc), already checked; NULL for a folder */
    uint32_t win_zip_size;
    int dos_src;                    /* CIV64_SRC_NONE: no DOS files */
    wchar_t dos_from[CIV64_PATH];   /* the folder or ZIP */
    uint8_t *dos_zip;               /* a ZIP's bytes (malloc), already checked; NULL for a folder */
    uint32_t dos_zip_size;
    /* extension AMS: the alternative sounds found (CIV64_SRC_NONE: none); each valid file's bytes (malloc) or NULL */
    int ams_src;
    wchar_t ams_from[CIV64_PATH];
    uint8_t *ams_wav[CIV64_AMS_SOUNDS];
    uint32_t ams_size[CIV64_AMS_SOUNDS];
    int ams_reason[CIV64_AMS_SOUNDS];   /* OPT-AUDIO-CUSTOM-02: host_win32.h HW_ALT_*, why each is or is not used */
    int ams_count;
} Civ64Found;

/* Finds both versions: 0, or -1 with a sentence in err.  cfg is loaded by the caller (it may be
 * changed and saved: a remembered choice, dos_ask). */
int civ64_locate(const wchar_t *data_arg, const wchar_t *dos_arg, const Civ64Where *w, Civ64Cfg *cfg,
                 Civ64Found *f, char *err, size_t n);
void civ64_found_free(Civ64Found *f);

/* "Locate DOS files..." (extension D3; ext-d1-draft-A.md 10.2, RV1-6): one file choice.  A choice that is not a
 * folder, CIV.EXE or a ZIP of the pinned DOS version is refused with its one message and the item ends (GAMEDATA-61
 * fix: no new dialog by itself); a valid one is copied into GameData as Civ-DOS.zip (GAMEDATA-61,
 * civ64_data_import; a refused copy is said once) for the next start, dos_data, dos_preferred and a dos_ask=never removed (civ64.cfg saved), with
 * one message.  The running game, its profiles and the DOS asset store are untouched (the store is
 * opened once per run, E.4.2).  `owner` (an HWND, or NULL) owns the file dialog and the messages, so
 * the game window waits disabled and stays below them.  1: recorded; 0: cancelled or refused. */
int civ64_locate_dos_choose(const Civ64Where *w, Civ64Cfg *cfg, void *owner);

/* Extension AMS: 1 when the n bytes d are a RIFF WAVE file civ64 plays (civ64_locate.h's rule above), else 0.
 * OPT-AUDIO-CUSTOM-02: a data chunk needs at least one sample byte after its header; a last chunk shorter than it
 * declares is still played as is. */
int civ64_wav_ok(const uint8_t *d, uint32_t n);
/* Options: validate without changing live resources, then (GAMEDATA-61) copy the selected files into GameData as the
 * edition's archive (civ64_data_import), which the next start reads; the location keys (*_data, *_preferred, and
 * dos_ask / music_ask) are removed.  One file choice: Cancel ends it, a refused one is said once and ends.  source: 0
 * Windows, 1 DOS, 3 alternate WAV; 1 copied, 0 cancelled or refused. */
int civ64_locate_options_choose(int source, const Civ64Where *w, Civ64Cfg *cfg, void *owner);
/* Tests: the file choice (1 with the path, 0 cancelled) and the messages; NULL restores the Windows
 * file dialog and the message box. */
typedef int (*Civ64PickFn)(const wchar_t *title, int dos, wchar_t out[CIV64_PATH]);
typedef void (*Civ64SayFn)(const char *text);
void civ64_locate_set_ui(Civ64PickFn pick_fn, Civ64SayFn say_fn);

/* The program's folder (GetModuleFileNameW without the file name): 0, or -1. */
int civ64_exe_dir(wchar_t out[CIV64_PATH]);

/* The save folder (the user's direction of 2026-10-29): Save beside civ64.exe, created when missing, while a file
 * can be created in it; else (the program's folder is not writable) Save in %LOCALAPPDATA%\civ64.  0 with the
 * folder in out, or -1 with the sentence in err. */
int civ64_save_dir(const Civ64Where *w, wchar_t out[CIV64_PATH], char *err, size_t n);

/* name (ignoring ASCII case) in GameData beside civ64.exe, a file: 1 with its path in out, or 0. */
int civ64_gamedata(const Civ64Where *w, const char *name, wchar_t out[CIV64_PATH]);
/* MODERN-03c: the Modern pack in GameData beside civ64.exe: the file Civ-Modern.zip, else the folder Civ-Modern
 * (ASCII case ignored): 1 with its path in out, or 0. */
int civ64_modern_pack(const Civ64Where *w, wchar_t out[CIV64_PATH]);

/* Extension 5.9 (ext-d1-draft-E.md E.3.3, decision E.18-1): a DOS folder must not be the data
 * directory.  Both final paths (CreateFileW with FILE_FLAG_BACKUP_SEMANTICS and
 * GetFinalPathNameByHandleW) compared ignoring case: equal is refused (-1 with the sentence in err);
 * a DOS folder inside the data directory is accepted (the virtual DOS sees only its top level). */
int civ64_dos_dir_ok(const wchar_t *dos_dir, const wchar_t *data_dir, char *err, size_t n);

/* MOD-01 (present/gmod.h, docs/graphics-mods-record.md): the graphics mod at path, a folder (its files and those of
 * its folders, not through links), a ZIP, or a file of the mod's folder (the file dialog picks a file: its folder),
 * read into m (gmod_init first) and checked by gmod_finish: 0, or -1 with a sentence in err (m then empty).  Only
 * the files whose names gmod_kind knows are read. */
int civ64_mod_open(const wchar_t *path, struct Gmod *m, char *err, size_t n);

/* CUSTOM-01 (present/gmodlist.h, docs/graphics-mods-record.md): the list of graphics mods, <root>\graphics-mods.cfg
 * beside civ64.cfg (root: the per-user folder).  civ64_mods_load: l emptied, then the file read into it: 1, 0 when
 * there is no file (or no root), -1 when it cannot be read.  civ64_mods_save: the file written whole (a .tmp file,
 * then replaced): 0, or -1 (no root, not written).  civ64_mods_start (once at the start): the list loaded, and MOD-04's
 * key graphics_mod migrated when the file does not exist (gmodlist_migrate: the first entry, selected, identity not
 * known until the mod opens), the list saved and, when that succeeded, the key removed from cfg in memory (civ64.cfg
 * drops it at its next save; a failed list save keeps the key): 1 when migrated, else 0. */
int civ64_mods_load(const wchar_t *root, struct GmodList *l);
int civ64_mods_save(const wchar_t *root, const struct GmodList *l);
int civ64_mods_start(const wchar_t *root, Civ64Cfg *cfg, struct GmodList *l);
/* A path between UTF-16 and the list's UTF-8: 0, or -1 (out empty). */
int civ64_mods_utf8(const wchar_t *path, char *out, size_t n);
int civ64_mods_wide(const char *path, wchar_t out[CIV64_PATH]);
/* CUSTOM-02 (D8): the identity of the mod at path (a folder, a ZIP or a file of the mod's folder) into id (emptied
 * first).  A Modern-format pack (a file named manifest.json, at any depth, holding "civ64-modern-pack"; the shallowest
 * one): MODERN-03c, manifest.json and the files it references (pmod.h pmod_manifest_files), named by their paths
 * relative to the manifest's folder (gmodlist.h gmodid_add_path); a ZIP of any size through res/zipf.h, a folder's
 * manifest found to MOD_DEPTH folders down, not through links; a referenced file missing is left out.  Otherwise the CivWin or CivDOS mod civ64_mod_open accepts: the files it reads (the run's gmod notes are
 * kept).  0, or -1 with a sentence in err (id empty). */
int civ64_mod_identity(const wchar_t *path, struct GmodId *id, char *err, size_t n);
/* CUSTOM-03: the path a Modern-format pack is loaded from (pmod.h present_modern_set_pack): a ZIP itself; a folder or
 * a file of it: the folder of its shallowest manifest.json holding "civ64-modern-pack" (to MOD_DEPTH folders down,
 * not through links).  0 with it in out, or -1 (no such manifest; out empty). */
int civ64_mod_pack_root(const wchar_t *path, wchar_t out[CIV64_PATH]);
/* MODERN-59 (the user's direction of 2026-11-14: a mod is copied into GameData as one archive, as the ports' files):
 * the mod at path (a ZIP, a folder, a file of its folder; id its identity, civ64_mod_identity) into GameData beside
 * civ64.exe (made when missing): a ZIP copied as it is, a folder written as one stored ZIP (a Modern pack: its root
 * folder and everything below it; a CivWin or CivDOS mod: the files civ64 reads from it); named Civ-Modern.zip for a
 * Modern pack, else Mod-<name>.zip, " (2)", " (3)"... when another mod has the name; written to a temporary name,
 * checked (the same identity) and then renamed, so a failed copy leaves nothing.  A ZIP already in GameData, or an
 * archive there holding the same mod, is used as it is (*copied 0).  0 with its full path in out and "GameData\<name>"
 * in rel (the list's entry, beside civ64.exe), *copied 1 when a copy was made; or -1 with a sentence in err. */
int civ64_mod_import(const Civ64Where *w, const wchar_t *path, const struct GmodId *id, wchar_t out[CIV64_PATH],
                     wchar_t rel[CIV64_PATH], int *copied, char *err, size_t n);
/* CUSTOM-03: a path for the C library's narrow file names (pmod_pack, zipf): the ANSI name, else the short name
 * when it has none.  0, or -1 (out empty). */
int civ64_narrow_path(const wchar_t *path, char *out, size_t n);

/* GAMEDATA-61 (the user's direction of 2026-11-14: "All the gamedata (dos, amiga etc.) including mods shall be copied
 * over to GameData folder and used from there within the App"; docs/gamedata-record.md section GAMEDATA-61): every
 * edition's files the player picks (or a location an earlier build remembered) are copied into GameData beside
 * civ64.exe as that edition's one archive, the name and layout gen/gamedata.py writes and the loaders read. */
enum {
    CIV64_ED_WINDOWS = 0,    /* Civ-Windows.zip: civ.exe (pinned), civdata0..4.rsc, civfonts.fon, the 23 sounds */
    CIV64_ED_DOS,            /* Civ-DOS.zip: tests/dos-files.txt's "req" files (pinned) and its pinned "snd" drivers */
    CIV64_ED_AMIGA,          /* Civ-Amiga.zip: pamiga_registry.h's files (pamiga_assets_open), pamiga_tunes.h's */
    CIV64_ED_ATARI,          /* Civ-AtariST.zip: GAME.PRG, patari_registry.h's pictures, the 11 texts */
    CIV64_ED_PC98,           /* Civ-PC98.zip: the pinned YSOUND.CVL, tests/pc98-files.txt's pinned files present */
    CIV64_ED_SNES,           /* Civ-SNES.zip: the pinned cartridge image as civilization.sfc, no copier header */
    CIV64_ED_MUSIC,          /* CustomMusicSfx.zip: the valid WAV files of the 24 sound names */
    CIV64_EDITIONS
};
/* The edition's archive name in GameData ("Civ-Windows.zip", ...) and its name in messages ("Windows", ...); NULL for
 * an unknown edition. */
const char *civ64_edition_zip(int ed);
const char *civ64_edition_name(int ed);
/* The files the edition's loader reads from path (a folder, a ZIP, the anchor or any file of the folder; Custom audio:
 * a WAV file of the folder; SNES: also the image itself), checked as the loaders check them (the pins), copied into
 * GameData beside civ64.exe (made when missing) as civ64_edition_zip(ed): stored entries at the archive's root, named
 * as the loaders name them.  path itself being that archive is used in place; an archive there with the same files
 * (names and bytes) is used again; otherwise the copy is written as GameData\civ64-import-partial.zip, read back
 * through the same checks (it must hold the same files), and only then renamed over the archive.  The source is only
 * read.  0 with the archive's path in out and *copied 1 when a copy was written (0: used as it was); or -1 with a
 * sentence in err (nothing in GameData changed, no partial file left). */
int civ64_data_import(const Civ64Where *w, int ed, const wchar_t *path, wchar_t out[CIV64_PATH], int *copied, char *err,
                      size_t n);

#endif /* CIV64_LOCATE_H */
