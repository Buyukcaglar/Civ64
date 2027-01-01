/*
 * mac_locate.h - where the macOS civ64 finds the game's files (unit MAC1; GAMEDATA-61 since 1.3): the twin of
 * win64/civ64_locate.h, with UTF-8 POSIX paths.  Every step, check and message is civ64_locate.h's, with these macOS
 * differences (the decisions of the 1.3 port):
 *   - GameData is ~/Library/Application Support/civ64/GameData (<user_root>/GameData; tests: $CIV64_SETTINGS_DIR/
 *     GameData), never beside Civ64.app (App Translocation, read-only volumes, the bundle's signature);
 *   - the Windows data directory stays ~/Library/Application Support/civ64/CivWin, where the Mac 1.2.5 application
 *     kept the extracted files and the saves: it is refreshed from GameData/Civ-Windows.zip (the manifest
 *     CivWin.manifest keeps the files the player changed, the saves included), because the macOS back end reads a
 *     folder (hm_set_datadir), not a ZIP in memory;
 *   - the dialogs are NSOpenPanel and NSAlert (hm_pick, hm_message_box), or the test hooks of mac_locate_set_ui.
 *
 * GAMEDATA-61 (the user's direction of 2026-11-14, docs/gamedata-record.md): every pick of an edition's files
 * (Windows, DOS, Amiga, Atari ST, PC-98, SNES, Custom music/sfx) is checked, copied into GameData as that edition's
 * one archive (mac_data_import: a checked temporary copy, then rename) and used from there; no location is remembered.
 *
 * The Windows version (required), first that applies:
 *   1. --data <dir|zip> (a folder read where it is; a ZIP extracted into CivWin, as 1.2.5);
 *   2. windows_preferred=1 with windows_data (copied in, the keys removed);
 *   3. GameData/Civ-Windows.zip (the keys removed);
 *   4. the Mac 1.2.5 state, in 1.2.5's order, each copied into GameData silently once and then read from there:
 *      CivWin.zip, Civ-Win.zip or Civ_Win.zip next to the application; a CivWin folder next to it;
 *   5. the application's folder itself when it holds civ.exe, read where it is (as Windows' step 3);
 *   6. the remembered windows_data (a folder or a ZIP; copied in, the keys removed); then 1.2.5's extracted CivWin
 *      folder itself (copied in; its saves stay where they are).  A copy that fails (GameData not writable) reads
 *      the location as 1.2.5 did and is tried again at the next start.  The saved games of a folder location
 *      (*.sav, *.map, civ.prf, famehall.civ) are copied into CivWin when absent there;
 *   7. the question (the only one at the start): a folder, civ.exe or a ZIP, copied into GameData.
 * The DOS version (optional, never asked at the start): --dos-data <dir|zip|none>; dos_preferred; GameData/
 *   Civ-DOS.zip; 1.2.5's CivDos.zip / Civ-Dos.zip / Civ_Dos.zip / CivDos folder next to the application and the
 *   remembered dos_data, each copied in silently.
 * Custom music and sound (never asked): --music-sfx <dir|zip|none>; music_preferred; GameData/CustomMusicSfx.zip;
 *   1.2.5's MusicSfx.zip / MusicSfx folder and the remembered music_data, copied in silently.
 * Amiga / Atari ST / PC-98 / SNES (mac_asset_start, mac_snes_start): the argument; the amiga_data / atari_data /
 *   pc98_data / snes_data key (copied in, the key removed); GameData's archive; 1.2.5's amiga / atarist folder next to
 *   the application (copied in).
 */
#ifndef CIV64_MAC_LOCATE_H
#define CIV64_MAC_LOCATE_H

#include <stddef.h>
#include <stdint.h>

#include "../present/gmodlist.h"
#include "../res/zip.h"
#include "mac_cfg.h"

#define MAC_PATH 1024
#define MAC_GAMEDATA "GameData"

enum {
    MAC_SRC_NONE = 0,
    MAC_SRC_ARG,
    MAC_SRC_ZIP,                    /* GameData's archive (Windows: extracted into CivWin) */
    MAC_SRC_FOLDER,
    MAC_SRC_EXEDIR,
    MAC_SRC_REMEMBERED,             /* an earlier location read where it is (its copy into GameData failed) */
    MAC_SRC_CHOSEN
};

#define MAC_DOS_EXE_SIZE 305030u
#define MAC_DOS_EXE_SHA256 "22de2748e3089793644c7e501e2a95b553010ddec34a7ff42f4395cf779c9c2a"
#define MAC_AMS_SOUNDS 24

typedef struct MacWhere {
    char exe_dir[MAC_PATH];         /* the folder holding the application */
    char user_root[MAC_PATH];       /* ~/Library/Application Support/civ64 (empty: no GameData, no extraction) */
    int quiet;                      /* never ask (tests) */
    const char *music_arg;          /* --music-sfx (NULL or empty: the lookup) */
} MacWhere;

typedef struct MacFound {
    int win_src;
    char win_dir[MAC_PATH];         /* the data directory */
    char win_from[MAC_PATH];        /* where its files came from (GameData's archive, a folder, --data) */
    int win_extracted;
    int win_kept;
    int dos_src;
    char dos_from[MAC_PATH];
    uint8_t *dos_zip;               /* the DOS ZIP in memory (GameData/Civ-DOS.zip), NULL for a folder */
    uint32_t dos_zip_size;
    int ams_src;
    char ams_from[MAC_PATH];
    uint8_t *ams_wav[MAC_AMS_SOUNDS];
    uint32_t ams_size[MAC_AMS_SOUNDS];
    int ams_count;
} MacFound;

int mac_locate(const char *data_arg, const char *dos_arg, const MacWhere *w, MacCfg *cfg, MacFound *f, char *err,
               size_t n);
void mac_found_free(MacFound *f);
/* "Locate DOS files...": the files chosen, checked and copied into GameData as Civ-DOS.zip for the next start, the
 * keys dos_data, dos_preferred and a dos_ask=never removed; one message.  1 copied, 0 cancelled or refused (said once;
 * the pick ends) (civ64_locate_dos_choose) */
int mac_locate_dos_choose(const MacWhere *w, MacCfg *cfg);
int mac_wav_ok(const uint8_t *d, uint32_t n);
/* the folder holding the application (or the bare program): 0, or -1 */
int mac_exe_dir(char out[MAC_PATH]);
/* a DOS folder must not be the data directory (civ64_dos_dir_ok): 0, or -1 with the sentence in err */
int mac_dos_dir_ok(const char *dos_dir, const char *data_dir, char *err, size_t n);

/* ---- GAMEDATA-61: the editions and their archives (civ64_locate.h CIV64_ED_*) ---- */
enum {
    MAC_ED_WINDOWS = 0,             /* Civ-Windows.zip: civ.exe (pinned), civdata0..4.rsc, civfonts.fon, the 23 sounds */
    MAC_ED_DOS,                     /* Civ-DOS.zip: tests/dos-files.txt's "req" files (pinned), its pinned "snd" drivers */
    MAC_ED_AMIGA,                   /* Civ-Amiga.zip: pamiga_registry.h's files (pamiga_assets_open), pamiga_tunes.h's */
    MAC_ED_ATARI,                   /* Civ-AtariST.zip: GAME.PRG, patari_registry.h's pictures, the 11 texts */
    MAC_ED_PC98,                    /* Civ-PC98.zip: the pinned YSOUND.CVL, tests/pc98-files.txt's pinned files present */
    MAC_ED_SNES,                    /* Civ-SNES.zip: the pinned cartridge image as civilization.sfc, no copier header */
    MAC_ED_MUSIC,                   /* CustomMusicSfx.zip: the valid WAV files of the 24 sound names */
    MAC_EDITIONS
};
/* "Civ-Windows.zip", ... and "Windows", ...; NULL for an unknown edition */
const char *mac_edition_zip(int ed);
const char *mac_edition_name(int ed);
/* <user_root>/GameData: 0, or -1 (no per-user folder, too long) */
int mac_gamedata_dir(const MacWhere *w, char out[MAC_PATH]);
/* the file `name` of GameData (ASCII case ignored): 1 with its path, else 0 (civ64_gamedata) */
int mac_gamedata(const MacWhere *w, const char *name, char out[MAC_PATH]);
/* civ64_data_import: the edition's files at path (a folder, a ZIP, a file of the folder; SNES: the image itself),
 * checked as their loader checks them, copied into GameData (made when missing) as mac_edition_zip(ed), stored, at
 * the archive's root.  path itself being that archive is used in place; an archive there with the same files (names
 * and bytes) is used again; otherwise GameData/civ64-import-partial.zip is written, read back through the same checks
 * (the same files), and only then renamed over the archive.  The source is never written.  0 with the archive's path
 * in out (*copied 1 when written), or -1 with the sentence in err (GameData unchanged, no partial file left). */
int mac_data_import(const MacWhere *w, int ed, const char *path, char out[MAC_PATH], int *copied, char *err, size_t n);

/* Options' choice of an edition's files (civ64_locate_options_choose, generalized to every edition; for a later
 * Options dialog or menu item): the open panel; Cancel: nothing changed, 0; the files checked (the edition's own
 * messages), copied into GameData (mac_data_import), the edition's location keys removed and civ64.cfg saved, one
 * closing message ("... Restart Civilization to use them."): 1; a refusal is said once and the pick ends: 0.  The
 * running game is unchanged; the next start reads the archive. */
int mac_locate_edition_choose(int ed, const MacWhere *w, MacCfg *cfg);
/* civ64_locate_options_choose's own sources: 0 Windows, 1 DOS, 3 the alternate WAV files */
int mac_locate_options_choose(int source, const MacWhere *w, MacCfg *cfg);

/* Tests: the file choice (1 with the path, 0 cancelled; kind 0 Windows, 1 DOS, 2 sounds, 3.. the other editions)
 * and the messages; NULL restores NSOpenPanel and NSAlert (hm_pick, hm_message_box). */
typedef int (*MacPickFn)(const char *title, int kind, char out[MAC_PATH]);
typedef void (*MacSayFn)(const char *text);
void mac_locate_set_ui(MacPickFn pick_fn, MacSayFn say_fn);

/* ---- the ports' sources (civ64_main.c AssetSource, asset_start, pc98_start, snes_start) ---- */
typedef struct MacAsset {
    char where[MAC_PATH];           /* a folder or a ZIP; empty: none (every read fails) */
    uint8_t *zip_data;              /* the ZIP in memory, NULL for a folder */
    uint32_t zip_size;
    ZipArchive zip;
    char prefix[ZIP_MAX_NAME + 1u]; /* the folder of the anchor in the ZIP */
} MacAsset;
/* path: a folder, a ZIP holding anchor (its folder is the source's), or a file (its folder): 0, or -1 (the reads then
 * fail, and the reader names the missing file) */
int mac_asset_open(MacAsset *s, const char *path, const char *anchor);
void mac_asset_close(MacAsset *s);
/* the readers' callback (PamigaRead, PatariRead, PdosP98Read): ctx a MacAsset; name '/' separated, ASCII case
 * ignored; the size (buf NULL) or the bytes read, -1 missing, empty or too large */
int mac_asset_read(void *ctx, const char *name, uint8_t *buf, uint32_t capacity);
/* asset_start: arg (--amiga-data / --atari-data, read where it is; "none": -1, not opened), else the remembered key
 * (copied into GameData first and removed; gone: GameData's archive), else GameData's archive, else 1.2.5's folder
 * `legacy` next to the application (NULL: none; copied into GameData); s opened on it (or on nothing): 0 */
int mac_asset_start(const MacWhere *w, MacCfg *cfg, MacAsset *s, const char *arg, const char *key, int ed,
                    const char *anchor, const char *legacy);
/* pc98_start's source: pc98_data (copied in) else GameData/Civ-PC98.zip, opened for pdos_p98_store_open(
 * mac_asset_read, s, ...) and the PC-98 audio (YSOUND.CVL): 0, or -1 for pc98_data=none */
int mac_pc98_start(const MacWhere *w, MacCfg *cfg, MacAsset *s);
/* the pinned SNES image at path (the file, the first pinned .sfc/.smc entry of a ZIP or file of a folder): malloc'd,
 * *n its size (a copier header kept: psnes_audio_open and psnes_gfx_open take both); NULL when none */
uint8_t *mac_snes_image(const char *path, uint32_t *n);
/* snes_start's image: snes_data (copied in, removed) else GameData/Civ-SNES.zip; where (MAC_PATH, may be NULL) gets
 * its path; NULL when there is none (or snes_data=none).  The caller frees it after psnes_audio_open/psnes_gfx_open. */
uint8_t *mac_snes_start(const MacWhere *w, MacCfg *cfg, uint32_t *n, char *where);

/* ---- graphics mods (civ64_locate.h MOD-01, CUSTOM-02/03, MODERN-59), for a later Custom card ---- */
/* a CivWin or CivDOS mod's folder (or a file of it) or ZIP read into m: 0, or -1 with err (civ64_mod_open) */
int mac_mod_open(const char *path, Gmod *m, char *err, size_t n);
/* a mod's identity (a Modern pack's manifest and referenced files, else the files mac_mod_open reads): 0 or -1 */
int mac_mod_identity(const char *path, GmodId *id, char *err, size_t n);
/* a Modern pack's root (the folder of its shallowest marked manifest.json; a ZIP: itself): 0, or -1 */
int mac_mod_pack_root(const char *path, char out[MAC_PATH]);
/* civ64_mod_import: the mod copied into GameData as Civ-Modern.zip (a Modern pack) or Mod-<name>.zip (" (2)"...), a
 * ZIP as it is, a folder as a stored ZIP, checked against id before its rename; an archive of GameData itself or one
 * there holding the same mod is used as it is.  out: the archive's path; rel: "GameData/<name>", relative to
 * user_root.  0 (*copied 1 when written) or -1 with err. */
int mac_mod_import(const MacWhere *w, const char *path, const GmodId *id, char out[MAC_PATH], char rel[MAC_PATH],
                   int *copied, char *err, size_t n);

#endif /* CIV64_MAC_LOCATE_H */
