/*
 * mac_mods.h - the list of graphics mods on the Mac (CUSTOM-01, CUSTOM-02, MODERN-57/59 of docs/graphics-mods-record.md;
 * the twin of win64/civ64_locate.c's civ64_mods_* and civ64_modern_pack).  Portable C over POSIX: no AppKit, so the
 * headless test (tests/test_mac_mods.c) reads and writes the same files.
 *
 * The list's file is <user_root>/graphics-mods.cfg (~/Library/Application Support/civ64, beside civ64.cfg), written
 * by present/gmodlist.c's gmodlist_format byte for byte as civ64.exe writes it (CR LF lines, the same header), and
 * read by gmodlist_parse, so one file serves both systems.  The macOS differences:
 *   - a relative entry ("GameData/Mod-x.zip", which mac_mod_import gives; civ64.exe's "GameData\Civ-Modern.zip") is
 *     relative to the per-user folder, where the Mac's GameData is (Windows: beside civ64.exe); '\' reads as '/';
 *   - the file is written to graphics-mods.cfg.tmp, flushed (fsync) and renamed over the file, as MoveFileExW with
 *     MOVEFILE_WRITE_THROUGH.
 */
#ifndef CIV64_MAC_MODS_H
#define CIV64_MAC_MODS_H

#include <stddef.h>

#include "../present/gmodlist.h"
#include "mac_cfg.h"
#include "mac_locate.h"

/* <root>/graphics-mods.cfg into out: 0, or -1 (no per-user folder, too long) */
int mac_mods_file(const char *root, char out[MAC_PATH]);
/* civ64_mods_load: l emptied, then the file read into it: 1, 0 when there is no file (or no root), -1 unreadable */
int mac_mods_load(const char *root, GmodList *l);
/* civ64_mods_save: the file written whole (a .tmp file, then renamed; the folder made when missing): 0, or -1 */
int mac_mods_save(const char *root, const GmodList *l);
/* civ64_mods_start (once at the start): the list loaded, and MOD-04's key graphics_mod migrated into it when the file
 * does not exist (the first entry, selected), the list saved and then the key removed from cfg in memory: 1 when
 * migrated, else 0 */
int mac_mods_start(const char *root, MacCfg *cfg, GmodList *l);
/* civ64_mods_wide's resolution: an entry's path as a file name: an absolute one as it is, a relative one under root
 * ('\' as '/').  0, or -1 (out empty) */
int mac_mods_path(const char *root, const char *entry, char out[MAC_PATH]);
/* the entry for a full path: "GameData/<name>" relative to root when it lies in root's GameData, else the path
 * itself.  0, or -1 */
int mac_mods_entry(const char *root, const char *full, char out[MAC_PATH]);
/* civ64_modern_pack: GameData's Modern pack in root: the file Civ-Modern.zip, else the folder Civ-Modern (ASCII case
 * ignored): 1 with its path in out, or 0 */
int mac_modern_pack(const char *root, char out[MAC_PATH]);

#endif /* CIV64_MAC_MODS_H */
