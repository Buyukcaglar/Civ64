/*
 * mac_custom.h - civ64's Custom graphics style on the Mac (CUSTOM-03, MODERN-48/57/59 of docs/graphics-mods-record.md
 * and docs/ext-MODKIT-record.md; the twin of win64/civ64_main.c's graphics_mod_start, modern_start, custom_* and the
 * HwCustomHooks it gives host_win32.c).  macos/civ64_mac.m calls these at its start and from its settings and profile
 * hooks; the app menu's items and a later Options dialog reach the list through host_macos.h's HmCustomHooks
 * (hm_custom_hooks()->action(HM_CUSTOM_*, i, owner)) or the same functions below.
 *
 * Custom is a style beside the profiles, remembered as graphics=custom.  Its selected entry of the list
 * (graphics-mods.cfg, macos/mac_mods.h) is
 *   - a Modern-format pack: shown at once by the Modern renderer (present_modern_set_pack) when the provenance is on
 *     since the start (a Modern pack in the list, GameData's Civ-Modern, or a mod kit remembered); else from the
 *     next start;
 *   - a CivWin or CivDOS mod (community tiles for the Windows or DOS graphics): read at the start of a run in the
 *     Custom style, shown in its profile (Windows for a mod with a CivWin part, else DOS) until a restart.
 * Switch Graphics (Shift+Command+Delete, Control+Shift+Backspace) has Custom as the step after the profiles while a
 * Modern pack of the list can be shown at once.  graphics=modern (an older civ64's) becomes Custom with a Modern pack
 * of the list, else GameData's Civ-Modern added to the list, else the Windows graphics.
 * "Add Mod…" copies the mod into GameData (mac_mod_import) as one archive; the list's entry is "GameData/<name>".
 */
#ifndef CIV64_MAC_CUSTOM_H
#define CIV64_MAC_CUSTOM_H

#include "../platform/macos/host_macos.h"
#include "mac_cfg.h"
#include "mac_locate.h"

/* The start, in civ64_mac.m's order:
 *   mac_custom_init: where and the settings (kept for the run), and save, civ64's settings hook (save_settings);
 *   mac_custom_mods_start(graphics_arg): the list loaded and, in a run starting in the Custom style (graphics=custom,
 *     no --graphics: graphics_arg -1), its CivWin or CivDOS mod opened, before the DOS store and the emulation read a
 *     file (a Modern pack is left to mac_custom_modern_start);
 *   mac_custom_modern_start: after obs_init, before the start profile: the provenance and the pack;
 *   mac_custom_start_profile(start): the profile to start in (start: the remembered / --graphics one);
 *   mac_custom_install: after the window: the hooks (hm_set_custom_hooks) and the app menu's items. */
void mac_custom_init(const MacWhere *w, MacCfg *cfg, void (*save)(void));
void mac_custom_mods_start(int graphics_arg);
int mac_custom_touched(void);                  /* FORUM-63: Custom chosen at some time in this run */
void mac_custom_modern_start(void);
int mac_custom_start_profile(int start);
void mac_custom_install(void);
/* civ64_mac.m's settings hook, before civ64.cfg is written: graphics=custom while Custom is chosen (or, after Custom
 * in this run, the style to come) */
void mac_custom_save_settings(MacCfg *cfg);
/* civ64_mac.m's profile hook, first: a switch other than Custom's own ends Custom (profile_chosen) */
void mac_custom_profile_chosen(int profile);

/* The list for an Options dialog (host_macos.h HmCustomHooks' members; i counts from 0) */
int mac_custom_count(void);
const char *mac_custom_name(int i);
int mac_custom_kind(int i);
int mac_custom_selected(void);
int mac_custom_state(void);
const char *mac_custom_reason(void);
/* HM_CUSTOM_ADD (the open panel; the new or already-listed entry's index, -1), HM_CUSTOM_REMOVE i, HM_CUSTOM_USE i
 * (selected; shown at once while Custom is chosen), HM_CUSTOM_CHOOSE (Custom chosen with the selected entry),
 * HM_CUSTOM_LEAVE (Custom no longer chosen; the caller switches the style), HM_CUSTOM_KIT ("Create Mod Kit…"),
 * HM_CUSTOM_KIT_SCREEN ("Add Screen to Mod Kit").  owner: unused (the panels are application modal) */
int mac_custom_action(int what, int i, void *owner);
/* Switch Graphics' step (HmCustomHooks.cycle) */
int mac_custom_cycle(void);

#endif /* CIV64_MAC_CUSTOM_H */
