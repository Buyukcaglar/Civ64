/*
 * civ64_cfg.h - the settings file of civ64.exe (extension S2 and R): %LOCALAPPDATA%\civ64\civ64.cfg,
 * the "Settings file" grant of the extension prompt (2.1).  It remembers the player's presentation
 * choices (scaling policy, filter, aspect, full screen; ext-X0-acceptance.md D7) and the locations of
 * the game's files (phase R).  The original game never reads it; nothing in it reaches the core.
 *
 * Format: UTF-8 text, one "key=value" per line; lines starting with '#' and lines without '=' are
 * kept as they are; keys are ASCII letters, digits, '_' and '.'; a later line of the same key wins.
 * Unknown keys are kept when the file is written again.  A missing or unreadable file is an empty
 * settings set (the first start).  Writing goes to civ64.cfg.tmp, then replaces civ64.cfg.
 */
#ifndef CIV64_CFG_H
#define CIV64_CFG_H

#include <stddef.h>
#include <wchar.h>

#define CIV64_CFG_LINES 64
#define CIV64_CFG_KEY 32
#define CIV64_CFG_VALUE 520            /* UTF-16 units, the terminating 0 included */
#define CIV64_CFG_MAX_BYTES 65536u

typedef struct Civ64CfgLine {
    char key[CIV64_CFG_KEY];           /* empty: a comment or other kept line (in value) */
    wchar_t value[CIV64_CFG_VALUE];
} Civ64CfgLine;

typedef struct Civ64Cfg {
    wchar_t path[CIV64_CFG_VALUE];     /* the file; empty: no per-user folder, nothing is saved */
    int count;
    Civ64CfgLine line[CIV64_CFG_LINES];
} Civ64Cfg;

/* The per-user folder %LOCALAPPDATA%\civ64 (SHGetKnownFolderPath(FOLDERID_LocalAppData)) into out:
 * 0, or -1 when it cannot be found.  DISPLAY-69 (tests only): the environment variable CIV64_SETTINGS_DIR, when
 * set and not empty, names the folder instead (a probe's own settings, as in the macOS build). */
int civ64_user_root(wchar_t *out, size_t n);

/* Loads <root>\civ64.cfg into c (root NULL or empty: an empty set that is never saved). */
void civ64_cfg_load(Civ64Cfg *c, const wchar_t *root);

/* The value of key, or NULL. */
const wchar_t *civ64_cfg_get(const Civ64Cfg *c, const char *key);

/* Sets (or adds) key: 0, or -1 for a bad key, a value too long or a full set. */
int civ64_cfg_set(Civ64Cfg *c, const char *key, const wchar_t *value);

/* Removes every line of key (extension D3: "Locate DOS files..." removes dos_ask): the number of
 * lines removed. */
int civ64_cfg_unset(Civ64Cfg *c, const char *key);

/* Writes the set (creating the per-user folder): 0, or -1 (nothing is remembered; not fatal). */
int civ64_cfg_save(const Civ64Cfg *c);

/* OPT-STATE-003 (docs/options-save-record.md): a change is staged on a copy of the saved set (the candidate) and
 * committed: the candidate written, then made the saved set: 0.  -1: not written; saved stays as it was, so a later
 * commit of another change cannot carry this one (the caller keeps its session values and may stage them again).
 * A set without a file (no per-user folder) is never written: the candidate becomes the saved set, and 1 says so. */
int civ64_cfg_commit(Civ64Cfg *saved, const Civ64Cfg *candidate);

/* Extension LP: the key wheel_zoom, the system menu's "Mouse wheel zooms the map": "1" on (the
 * default), "0" off; anything else, or no such key, reads as absent.  civ64_cfg_wheel_zoom: 1, 0, or
 * -1 for absent (the default, on, applies).  civ64_cfg_set_wheel_zoom: civ64_cfg_set's result. */
int civ64_cfg_wheel_zoom(const Civ64Cfg *c);
int civ64_cfg_set_wheel_zoom(Civ64Cfg *c, int on);

/* Extension WL (docs/ext-WL-record.md): the key windowless, Display's "Windowless play": "1" on, "0" off (the
 * default); anything else, or no such key, reads as absent.  civ64_cfg_windowless: 1, 0, or -1 for absent (off
 * applies).  civ64_cfg_set_windowless: civ64_cfg_set's result.  Written only after the player's change in the run. */
int civ64_cfg_windowless(const Civ64Cfg *c);
int civ64_cfg_set_windowless(Civ64Cfg *c, int on);

/* ---- extension UX3 (begin; the user's direction of 2026-10-16 about 10:21: "4:3 aspect ratio for 320 x
 * 200 screens" the default again) ----
 * The key aspect_4_3, the system menu's "4:3 aspect ratio for 320 x 200 screens": "1" checked, "0"
 * unchecked; anything else, or no such key, reads as absent (the default, 4:3, applies).  It is written
 * only when the player changed the item through the menu in that run (civ64_main.c save_settings); a
 * command-line --aspect is for its run only and never written, as --graphics.
 * Every earlier build wrote its aspect key at every save and at the exit (F111), the default included:
 * "aspect" (D3b1..UX2, default 4:3) and "aspect_320x200" (UX2, default square).  A stored value there is
 * mostly that build's default, not a choice, so neither old key is ever read, and civ64_cfg_set_aspect
 * removes both at every save (the one migration of UX3: a deliberate square choice made in build ux2
 * comes back as 4:3 once).
 * civ64_cfg_aspect: 1 (4:3), 0 (square), -1 absent.  civ64_cfg_set_aspect(c, chosen): both old keys
 * removed; chosen 1 or 0 (the player's choice in this run) written as aspect_4_3; chosen -1 (no choice in
 * this run) leaves aspect_4_3 as it is.  0, or -1 when the new key cannot be set (civ64_cfg_set). */
int civ64_cfg_aspect(const Civ64Cfg *c);
int civ64_cfg_set_aspect(Civ64Cfg *c, int chosen);
/* Extension A43: the key aspect_play_4_3, Display's "4:3 aspect ratio for 320 x 200 DOS gameplay": "1" checked,
 * "0" unchecked; civ64_cfg_aspect_play gives 1, 0 or -1 (absent or anything else: off).  civ64_cfg_set_aspect_play(c,
 * chosen): chosen 1 or 0 (the player's choice in this run) written; -1 leaves the key as it is.  0, or -1 when it
 * cannot be set.  --aspect is for its run only and never written. */
int civ64_cfg_aspect_play(const Civ64Cfg *c);
int civ64_cfg_set_aspect_play(Civ64Cfg *c, int chosen);
/* ---- extension UX3 (end) ---- */

#endif /* CIV64_CFG_H */
