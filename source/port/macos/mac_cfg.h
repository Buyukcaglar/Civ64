/*
 * mac_cfg.h - the settings file of the macOS civ64 (unit MAC1, docs/verify/BRIEF-mac.md): the twin of
 * win64/civ64_cfg.h with UTF-8 strings in place of UTF-16 ones.  The file is
 * ~/Library/Application Support/civ64/civ64.cfg (the counterpart of %LOCALAPPDATA%\civ64\civ64.cfg).
 *
 * The format and every rule are civ64_cfg.h's: UTF-8 text, one "key=value" per line; lines starting with '#'
 * and lines without '=' are kept as they are; keys are ASCII letters, digits, '_' and '.'; a later line of the
 * same key wins; unknown keys are kept when the file is written again; a missing or unreadable file is an empty
 * set (the first start); writing goes to civ64.cfg.tmp, then replaces civ64.cfg.  The keys are the Windows
 * build's (scale_mode, filter, aspect_4_3, aspect_play_4_3, fullscreen, graphics, zoom, wheel_zoom, windowless,
 * crt_scanlines, one_to_one, audio_source, alt_sounds, windows_data, dos_data, dos_ask, music_data, music_ask, layout_screen,
 * dos_graphics, play_style, window_presentation, native_game_menu, popup_scale, tool_scale), except the
 * window placement, which macOS keeps as an NSWindow frame string under window_mac (FIDELITY entry of MAC1).
 */
#ifndef CIV64_MAC_CFG_H
#define CIV64_MAC_CFG_H

#include <stddef.h>

#define MAC_CFG_LINES 64
#define MAC_CFG_KEY 32
#define MAC_CFG_VALUE 1040             /* UTF-8 bytes, the terminating 0 included */
#define MAC_CFG_MAX_BYTES 65536u

typedef struct MacCfgLine {
    char key[MAC_CFG_KEY];             /* empty: a comment or other kept line (in value) */
    char value[MAC_CFG_VALUE];
} MacCfgLine;

typedef struct MacCfg {
    char path[MAC_CFG_VALUE];          /* the file; empty: no per-user folder, nothing is saved */
    int count;
    MacCfgLine line[MAC_CFG_LINES];
} MacCfg;

/* The per-user folder ~/Library/Application Support/civ64 into out (tests: the absolute folder in the environment
 * variable CIV64_SETTINGS_DIR instead): 0, or -1 when it cannot be found. */
int mac_user_root(char *out, size_t n);

/* Loads <root>/civ64.cfg into c (root NULL or empty: an empty set that is never saved). */
void mac_cfg_load(MacCfg *c, const char *root);

/* The value of key, or NULL. */
const char *mac_cfg_get(const MacCfg *c, const char *key);

/* Sets (or adds) key: 0, or -1 for a bad key, a value too long or a full set. */
int mac_cfg_set(MacCfg *c, const char *key, const char *value);

/* Removes every line of key: the number of lines removed. */
int mac_cfg_unset(MacCfg *c, const char *key);

/* Writes the set (creating the per-user folder): 0, or -1 (nothing is remembered; not fatal). */
int mac_cfg_save(const MacCfg *c);

/* The keys with a 1 / 0 value (civ64_cfg.h): 1, 0, or -1 for absent or anything else. */
int mac_cfg_flag(const MacCfg *c, const char *key);
int mac_cfg_set_flag(MacCfg *c, const char *key, int on);

/* civ64_cfg_set_aspect's rule (extension UX3): the keys aspect and aspect_320x200 of earlier builds go at every
 * save; chosen 1 or 0 (the player's menu choice in this run) is written as aspect_4_3, -1 leaves it as it is. */
int mac_cfg_set_aspect(MacCfg *c, int chosen);
/* extension A43: aspect_play_4_3 likewise (-1 leaves it) */
int mac_cfg_set_aspect_play(MacCfg *c, int chosen);

#endif /* CIV64_MAC_CFG_H */
