/*
 * host_win32.h - set-up of the Win32 back end (host_win32.c) for civ64.exe and its tests.
 */
#ifndef CIV_HOST_WIN32_H
#define CIV_HOST_WIN32_H

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

/* The game's files (the user's direction of 2026-10-29: read where they are, never extracted or copied):
 * a read-only source, the folder hw_set_datadir names (absolute, no trailing separator) or the ZIP whose
 * bytes hw_set_datazip borrows (the caller keeps them alive; its files are those in the folder of its one
 * civ.exe), and the save folder hw_set_savedir names, which receives everything the game writes.  The back
 * end's file services, sound and file choice see one directory: a file of the save folder hides the
 * source's file of the same name (reads look there first, listings are the union), and a write to a file
 * only the source holds copies it into the save folder first.  Without a save folder the source folder
 * itself is written (the tests); a ZIP source then takes no writes.  Each setter replaces the earlier
 * source (datadir, datazip) or save folder; 0, or -1 when the name is too long or the ZIP is refused
 * (unreadable, no civ.exe or more than one).  NULL or empty: none. */
int hw_set_datadir(const wchar_t *dir);
int hw_set_datazip(const uint8_t *zip, uint32_t size);
int hw_set_savedir(const wchar_t *dir);

/* The host window: scale 0 = the largest integer factor whose 640k x 480k client fits the work
 * area of the monitor that holds the cursor; visible 0 creates it hidden (tests).  0, -1 when the
 * drawing surface (the DIB section or its DC) cannot be created, -2 when the window cannot. */
int hw_create_window(int scale, int visible);
/* Extension S2 (DESIGN.md 12.2): the first client cw x ch when both are > 0 (--window), else as
 * hw_create_window; fullscreen 1 starts in full screen. */
int hw_create_window_ex(int scale, int cw, int ch, int fullscreen, int visible);
/* FIDELITY F111 and extension LP: the remembered placement for the next hw_create_window_ex (the
 * window's normal rectangle in SCREEN coordinates and the maximized state; the 2026-10-11 direction
 * "remember its last position"); used unless the call gives scale, cw or ch.  The window starts
 * there while Windows can give the rectangle and its title bar can be reached (extension UX4); else,
 * or with nothing remembered, see hw_place_decide.  hw_placement: the window's windowed placement now
 * (in full screen the one it returns to; extension UX4: after a remembered value was not used, the
 * rectangle the window really got, which civ64 writes back at exit); 0 without a window. */
void hw_set_placement(int l, int t, int r, int b, int maximized);
int hw_placement(int *l, int *t, int *r, int *b, int *maximized);

/* Extension LP (the user's direction of 2026-10-11 about 22:15 UTC: centred on the first start,
 * remembered afterwards, "entirely off-screen" back to the top-left corner): the pure decision of
 * where the window goes at start-up, for the Win32 code and its tests.  Rectangles are screen
 * coordinates, l/t inclusive, r/b exclusive.
 *   areas, narea  every monitor's WORK AREA (extension UX4; LP had the monitor rectangles: a title bar
 *               under a taskbar cannot be reached);
 *   work        the primary monitor's work area ("the screen": the taskbar is not covered);
 *   want        the remembered window rectangle, used when have is not 0 (have 0: none remembered,
 *               or --window/--scale gave the size);
 *   def_w, def_h  the default first window size (outer, at the primary monitor's DPI);
 *   fit         extension UX4: the largest window Windows gives (max_w x max_h, WM_GETMINMAXINFO's
 *               ptMaxTrackSize; 0: no limit) and the title bar strip's height (strip: the frame's top
 *               edge to the client, at the window's DPI; 0: any overlap counts); NULL: no limit, any
 *               overlap (LP's rule, for tests).
 * HW_PLACE_CENTRED (no placement remembered): def_w x def_h centred horizontally and vertically in
 *   the work area (never above or left of it).
 * HW_PLACE_KEPT: Windows can give the remembered rectangle as it is (positive size, not larger than
 *   fit's largest window) and a usable part of its title bar strip lies in one work area
 *   (hw_place_usable): it keeps its position and size (partly off-screen, or straddling two monitors).
 * HW_PLACE_TOPLEFT: else (entirely off-screen, only a sliver or the bottom on a display, empty, or too
 *   large; the user's LP-8 value of 2026-10-16 with its 6187 x 6542 window): the work area's top-left
 *   corner, the remembered size when that fits the work area, else def_w x def_h clamped to the work
 *   area (hw_place_corner).
 * Without any work area (narea 0) nothing is usable, so the result is HW_PLACE_TOPLEFT.
 * Extension UX4 (the user's LP-8 result of 2026-10-16): hw_create_window_ex checks the rectangle
 * Windows actually gave once more (GetWindowRect after the move, at the window's DPI); when its title
 * bar is not usable it goes to the corner by the same rule (HW_PLACE_MOVED). */
typedef struct HwPlaceRect {
    int32_t l, t, r, b;
} HwPlaceRect;
/* extension UX4 (begin) */
typedef struct HwPlaceFit {
    int32_t max_w, max_h;   /* the largest outer window size; 0: no limit */
    int32_t strip;          /* the title bar strip's height; 0: any overlap */
} HwPlaceFit;
/* 1 when the rectangle's title bar strip (its top `strip` rows, the whole rectangle when it is lower) lies
 * in one work area by at least half the strip's height and by a width of at least twice the strip's height
 * (the strip's whole width when narrower): enough of the caption to see it and drag it.  An empty
 * rectangle: 0.  strip 0: any positive overlap. */
int hw_place_usable(const HwPlaceRect *areas, int narea, const HwPlaceRect *r, int32_t strip);
/* The corner rule: work's top-left, w x h when positive and fitting work, else def_w x def_h clamped
 * to work. */
void hw_place_corner(const HwPlaceRect *work, int32_t w, int32_t h, int32_t def_w, int32_t def_h,
                     HwPlaceRect *out);
/* HW_PLACE_MOVED: hw_create_window_ex's check after the move found the title bar unreachable */
enum { HW_PLACE_CENTRED = 0, HW_PLACE_KEPT = 1, HW_PLACE_TOPLEFT = 2, HW_PLACE_MOVED = 3 };
/* Tests: the last hw_create_window_ex's placement (HW_PLACE_*; -1 before any) and the fit it used. */
int hw_place_last(HwPlaceFit *fit);
/* extension UX4 (end) */
int hw_place_decide(const HwPlaceRect *areas, int narea, const HwPlaceRect *work, int have,
                    const HwPlaceRect *want, int32_t def_w, int32_t def_h, const HwPlaceFit *fit,
                    HwPlaceRect *out);
void hw_destroy_window(void);
int hw_scale(void);
/* Full screen: a WS_POPUP window over the nearest monitor's rectangle (hw_full_rect); 0 restores
 * the window's style and placement. */
void hw_set_fullscreen(int on);
int hw_fullscreen(void);
void hw_full_rect(int *l, int *t, int *r, int *b);
/* extension ICO1: how often the window's own icons (WM_SETICON ICON_BIG / ICON_SMALL, the application icon) were
 * cleared and set again: at the window's creation and at every full-screen switch (tests) */
uint32_t hw_icon_sets(void);
/* extension ICO1 (tests): the module whose icon resource 1 the next window loads (NULL: civ64.exe itself; the tests
 * give civ64.exe loaded as a resource file, since their own program has no icon) */
void hw_set_icon_module(void *module);
/* The scaling policy, filter and aspect (present/scale.h values): the picture again, the cursor
 * at the new factors, the system menu's marks. */
void hw_set_presentation(int policy, int filter, int aspect);
/* The system menu's marks and grayed items from the current state (the options, full screen, the
 * profile to come, the map zoom, the wheel item; since the Options dialog Full screen and the zoom items
 * only).  Extension UX2: also on WM_INITMENU (whatever menu it names) and
 * WM_INITMENUPOPUP of the window menu (extension HM: and of its submenus), so the marks are current
 * whenever it opens. */
void hw_update_menu(void);
/* Extension UX2: the run's start profile (civ64_start_graphics's choice): the DOS profile when
 * requested and registered, else the Windows profile (the fallback when the DOS files are missing);
 * present_start_profile, then the system menu's marks.  The profile started. */
int hw_start_profile(int profile);
/* The About box (the system menu's "About...", FIDELITY F108): modal over the host window; nothing
 * in quiet mode. */
void hw_about(void);
/* Options source numbers: 0 Windows, 1 shared DOS directory, 2 Amiga,
 * 3 custom WAV pack, 4 Atari ST, 5 PC-98, 6 SNES.  (MOD-04's source 7, the graphics mod row with its Clear,
 * HW_OPTIONS_CLEAR, is gone since CUSTOM-03: the Custom card's list holds the mods.)
 * Browse receives the modal Options HWND. Paths are borrowed, used synchronously.
 * READY describes a usable backend in this run. RESTART is a saved location
 * change; CONFIGURED only means a known location (stored or discovered),
 * never renderer support.
 * PC-98/SNES locations can be prepared before their renderers are implemented.
 * NOT_BUILT (OPT-STATE-001, 2026-10-29): this build leaves the source's renderer
 * out (CIV_OBSERVER 0: DOS, Amiga, Atari ST); never READY.  The dialog names
 * that reason first, then restart, missing files, warnings (docs/options-state-record.md). */
enum { HW_SOURCE_READY = 1, HW_SOURCE_RESTART = 2, HW_SOURCE_INCOMPLETE = 4,
       HW_SOURCE_CONFIGURED = 8, HW_SOURCE_NOT_BUILT = 16 };
void hw_set_options_sources(void (*browse)(int source, void *owner),
                            const wchar_t *(*path)(int source), int (*state)(int source));
/* GAMEDATA-61 fix: the test's seam of the Options dialog's pick guard (host_options.inc opt_pick): 1 when a pick whose
 * closing dialog clicks the card again runs once, and the next click picks again */
int hw_options_pick_test(void);
/* OPT-STATE-002: the location whose files this run uses (the loaded origin; "" or NULL: none), while path above
 * gives the location saved for the next start.  The Options dialog shows both when a restart is pending.  NULL
 * (the default): the dialog shows the saved location only. */
void hw_set_options_loaded(const wchar_t *(*loaded)(int source));
/* MODERN-03c (tests): the Options dialog's Modern card as it would show now: its status line, *ready (NULL allowed)
 * 1 when the card can be chosen (a pack loaded, the provenance on since the start) */
const wchar_t *hw_options_modern_card(int *ready);
/* CUSTOM-03 (docs/graphics-mods-record.md; plan D7, D8): the Options dialog's ninth graphics card, Custom, and its
 * list of graphics mods (the panel "Custom graphics mods" below the cards).  civ64 owns the list (graphics-mods.cfg)
 * and what Custom shows; the dialog asks it through these hooks, each called on the window's thread.  Without hooks
 * (the default) the card says "No mods added" and cannot be chosen, and the list is empty.
 *   count, name(i), kind(i): the entries, in the list's order: the name the player knows (the path's last
 *     component), its HW_MOD_* bits (0: not known yet, a migrated entry that has not opened; HW_MOD_NOW when, once
 *     used, it could be shown in this run).
 *   selected: the entry Custom uses, -1 none.
 *   state: HW_CUSTOM_* bits for the card (below); reason: the sentence why the selected entry cannot be used.
 *   modern_state: the Modern card's HW_SOURCE_* (GameData's pack; Custom may have another pack loaded).
 *   action(what, i, owner): ADD (a file dialog owned by owner: the entry added, or the one already in the list (D8),
 *     becomes the selected one; returns its index, -1 when nothing was added), REMOVE entry i, USE entry i (it becomes
 *     the selected one, shown at once while Custom is chosen and it can be), CHOOSE (the Custom card), LEAVE (another
 *     card i is about to be chosen: Custom is no longer chosen, GameData's pack again in place of a Custom pack).
 *     REMOVE, USE, CHOOSE, LEAVE return 1 when something changed.
 *   cycle: Ctrl+Shift+Backspace and "Switch graphics": 1 when civ64 took the step itself (Custom is a step of the
 *     cycle only while it can be shown at once: a Modern-format pack, after Modern), else 0 for the profiles' cycle.
 * hw_player_profile is the host's switch for the hooks: the chord's and the cards' path (present_player_profile, its
 * refusal's message, the menu's marks, the profile hook).
 * MODERN-48: the Modern card is gone; the Custom card (the eighth and last) holds it.  civ64 lists GameData's own
 * Modern pack as the list's first entry, "Modern", of kind HW_MOD_MODERN | HW_MOD_BUILTIN: always there, never
 * removed (Remove disabled), used like any other entry; it is the one in use while no other entry is selected.  The
 * Custom card with it is exactly the old Modern card (the Modern style of GameData's pack, remembered as
 * graphics=modern): its status and readiness are the Modern style's (modern_state), its mark the Modern style to come;
 * CHOOSE with it switches to that style.  The cycle has Modern once: as the built-in entry, or as Custom's pack. */
enum { HW_MOD_CIVWIN = 1, HW_MOD_CIVDOS = 2, HW_MOD_MODERN = 4,
       HW_MOD_NOW = 8,                         /* kind's extra bit: once used, the entry can be shown in this run */
       HW_MOD_BUILTIN = 16 };                  /* MODERN-48: the built-in Modern entry (not removable) */
enum { HW_CUSTOM_CHOSEN = 1,                   /* Custom is the style chosen: shown, or for the next start */
       HW_CUSTOM_LIVE = 2,                     /* the selected entry can be shown in this run */
       HW_CUSTOM_RESTART = 4,                  /* the selected entry is used after a restart */
       HW_CUSTOM_REFUSED = 8,                  /* the selected entry cannot be used (reason) */
       HW_CUSTOM_MOD_WIN = 16,                 /* the run's mod (a Custom start) is in the Windows graphics */
       HW_CUSTOM_MOD_DOS = 32 };               /* ... in the DOS graphics, until a restart */
enum { HW_CUSTOM_ADD, HW_CUSTOM_REMOVE, HW_CUSTOM_USE, HW_CUSTOM_CHOOSE, HW_CUSTOM_LEAVE,
       HW_CUSTOM_KIT,                          /* MODERN-57: "Create mod kit..." (Options, Custom) */
       HW_CUSTOM_KIT_SCREEN };                 /* MODERN-57: the window menu's "Add screen to mod kit" */
typedef struct HwCustomHooks {
    int (*count)(void);
    const wchar_t *(*name)(int i);
    int (*kind)(int i);
    int (*selected)(void);
    int (*state)(void);
    const wchar_t *(*reason)(void);
    int (*modern_state)(void);
    int (*action)(int what, int i, void *owner);
    int (*cycle)(void);
} HwCustomHooks;
void hw_set_custom_hooks(const HwCustomHooks *h);   /* copied; NULL: none */
void hw_player_profile(int profile);
/* CUSTOM-03 (tests): the Custom card as the dialog shows it now: its status, *ready (NULL allowed) 1 when it can be
 * chosen, *chosen (NULL allowed) 1 when it is marked */
const wchar_t *hw_options_custom_card(int *ready, int *chosen);
/* The About box's title, "About Sid Meier's Civilization 64bit v1.0" (extension LP; tests pin it). */
const wchar_t *hw_about_title(void);
const wchar_t *hw_about_url(void);    /* extension PAU1: the link the About box shows and opens */
/* The About box's licence text (extension LP: its closing note names "Sid Meier's Civilization 64bit"), then
 * libmt32emu's notice and its GNU LGPL 2.1 from civ64.exe's RCDATA 3 (OPT-AUDIO-MT32-03; hw_set_icon_module's
 * module when set) */
const wchar_t *hw_about_license(void);
/* The system's colour preference (FIDELITY F109): 1 when the title bar, the system menu and the
 * About box are dark.  hw_set_theme: tests; -1 follows the system (the default), 0 light, 1 dark. */
int hw_dark(void);
void hw_set_theme(int mode);
/* Called after the player changed a presentation setting (system menu, Alt+Enter), ended a move
 * or a size, maximized or restored the window (F111); civ64 saves them in civ64.cfg. */
void hw_set_settings_hook(void (*fn)(void));
/* OPT-STATE-003 (docs/options-save-record.md): what the settings hook's last save did, for the Options dialog.
 * SAVED (the default): nothing waits.  UNSAVED: the run uses the choices, civ64.cfg could not be written; the
 * dialog says so and offers Retry save (the settings hook again).  NO_FILE: no per-user folder, nothing is ever
 * saved.  An unknown state reads as SAVED. */
enum { HW_SETTINGS_SAVED = 0, HW_SETTINGS_UNSAVED = 1, HW_SETTINGS_NO_FILE = 2 };
void hw_set_settings_saved(int state);
int hw_settings_saved(void);
/* Extension D3 (ext-d1-draft-A.md 10.2, 11): called after the player's accepted profile switch
 * (Ctrl+Shift+Backspace, the system menu's profile items) with the profile to come
 * (PRESENT_PROFILE_*); civ64 remembers it as the settings key graphics.  A refused switch shows its
 * message or beeps (present_player_profile) and calls nothing. */
void hw_set_profile_hook(void (*fn)(int profile));
/* OPT-GFX-EGA-07: the DOS cards (0 DOS VGA, 1 DOS EGA, 2 PC-98).  MODERN-52: every driver in use this run is an
 * instance of the DOS profile (present_dos_driver_ready), so a card switches live: the driver's request
 * (present_request_dos_driver), then the DOS profile's as for any style.  The hook gets the DOS card chosen whenever
 * its driver is accepted, before the DOS profile's request; civ64 remembers it as the keys graphics and dos_graphics.
 * A driver not in use beeps and calls nothing. */
void hw_set_dos_driver_hook(void (*fn)(int ega));
/* The system menu's "Locate DOS files..." (RV1-6): civ64 asks for the DOS files and records them for
 * the next start (civ64_locate_dos_choose); nothing in the running game changes. */
void hw_set_locate_hook(void (*fn)(void));
void hw_set_amiga_locate_hook(void (*fn)(void));
/* Since the Options dialog (2026-10-28; host_options.inc) the window menu is Windows' items, "Full screen",
 * "Options...", the three zoom items, "About..." (both with U+2026) and "Close"; the Display and Graphics items
 * below, and "Alternative music/soundfx", are the dialog's controls, which send the same commands (civ_command)
 * with the same hooks.  No menu item sends the Locate commands any more: the dialog chooses file locations through
 * hw_set_options_sources; hw_set_locate_hook and hw_set_amiga_locate_hook stay, as the SC_CIV_*_LOCATE commands
 * do, until the macOS host has its Options dialog (OPT-MAC-02/03).  HM's hw_set_dos_present_hook left with the
 * Graphics submenu (the macOS host keeps its own hm_set_dos_present_hook).  The layout below is HM's, as history.
 * Extension HM (the user's interim task of 2026-10-17): the window menu's layout is
 *   Restore, Move, Size, Minimize, Maximize (the system's), separator, "Full screen" Alt+Enter, the submenus
 *   "Display" (extension WL: check "Windowless play" and a separator first; radio "Integer scaling (whole steps)" /
 *   "Fit to window"; radio "Nearest-pixel filter" / "Sharp filter"; check "4:3 aspect ratio for 320 x 200 DOS intro screens" (extension A43; was "Correct 320 x 200 to 4:3"
 *   with U+00D7) and check "4:3 aspect ratio for 320 x 200 DOS gameplay" (A43; grayed without the observer)), "Map zoom" ("Zoom out" Ctrl+Shift+Minus /
 *   "Normal zoom" "Ctrl+Shift+0, Home" (checked at level 0) / "Zoom in" Ctrl+Shift+Plus, one step each, the chords'
 *   commands (the user's request of 2026-10-24); check "Mouse wheel zooms map") and
 *   "Graphics" (radio "Windows graphics" / "DOS graphics"; "Switch graphics" Ctrl+Shift+Backspace, the chord's
 *   command; "Locate DOS files..." with U+2026), separator, "About..." (U+2026), separator, "Close" Alt+F4 (SC_CLOSE,
 *   the default item; UX1's exit).  Commands from the submenus arrive as WM_SYSCOMMAND with the item's id.
 *   While HM's hook answered 1, the Graphics submenu showed "DOS files present", disabled, in place of "Locate DOS
 *   files..." (the run's DOS graphics available or a Locate that succeeded in the run). */
/* extension M (ext-d1-draft-D.md 13): called with the new level (-1, 0, 1) when the player changes
 * the map zoom by chord, wheel or system menu (civ64: the settings key zoom); NULL: none */
void hw_set_zoom_hook(void (*fn)(int level));
/* Extension LP (the user's request of 2026-10-11): the system menu's checkable item "Mouse wheel
 * zooms the map" (SC 0x10F0), checked by default.  Unchecked, the wheel does nothing over the map;
 * in either state it never reaches the game (I8), and the zoom chords, the zoom items, --zoom and the
 * harness' zoom command are unaffected.  hw_set_wheel_zoom: the state at start (civ64: the settings
 * key wheel_zoom) and tests, no hook; the player's choice calls the hook with the new state (civ64
 * remembers it); a build without the observer has no zoom: the item is grayed and not changed. */
void hw_set_wheel_zoom(int on);
int hw_wheel_zoom(void);
void hw_set_wheel_hook(void (*fn)(int on));
/* Extension WL (docs/ext-WL-record.md; the orchestrator's answer 1 of 2026-10-18): Display's first item "Windowless
 * play" (SC 0x1110, check; a separator below it), the presentation's windowless play mode (present.h
 * present_set_windowless).  hw_set_windowless: the state at start (civ64: --windowless, else the settings key
 * windowless) and tests, no hook; 0 when refused (CIV_OBSERVER 0: the item is grayed and never changes).  The player's
 * choice calls the hook with the new state, then the settings hook (civ64 remembers it). */
int hw_set_windowless(int on);
void hw_set_windowless_hook(void (*fn)(int on));
/* OPT-DISPLAY-MODEL-01..03 (present/pdisplay.h, docs/display-model-record.md): the display axes. hw_set_display: the
 * start (civ64: the settings' play_style, window_presentation and native_game_menu, else the old windowless, with
 * --windowless for the run's play style), no hook; the axes in effect are shown at once. unknown: the settings'
 * values not understood (PDISPLAY_BAD_*; the Options' note until the player chooses that axis); hw_display_unknown
 * gives what is left. hw_set_windowless(on) is the start for the play style alone. hw_display: the intent and the
 * axes in effect (either may be NULL); 1 while a change waits for the mouse to be released (the emulated capture: a
 * game window, menu, scroll, move or size loop).
 * The play style's choice (the Options rows, the command 0x1110) goes through one transition, then calls the
 * windowless hook with the chosen style and the settings hook; a choice of the subtype (the Options' Simulated
 * Windows 3.1) calls hw_set_subtype_hook with it, then the settings hook. A waiting change takes effect at the
 * first host poll after the release. */
struct PDisplayAxes;
void hw_set_display(const struct PDisplayAxes *intent, int unknown);
int hw_display(struct PDisplayAxes *intent, struct PDisplayAxes *effective);
int hw_display_unknown(void);
void hw_set_subtype_hook(void (*fn)(int subtype));
/* OPT-DISPLAY-NATIVE-MENU (docs/native-menu-record.md): the native menu's choice (the Options' "OS native menu")
 * calls hw_set_native_menu_hook with it, then the settings hook. hw_native_menu_shown: 1 while the window's menu bar
 * shows the game's menus (the native menu on, the Windows graphics shown, a game window with a menu).
 * hw_game_menu_steps: the game's steps run while its native menu was open (tests). */
void hw_set_native_menu_hook(void (*fn)(int on));
int hw_native_menu_shown(void);
uint32_t hw_game_menu_steps(void);
/* NW-14 (docs/native-windows-record.md 13): with OS native windows in effect and shown, the native menu is attached to
 * the host window of the Win16 window that owns it, else to the civ64 window. hw_native_menu_window: the window that
 * holds it (an HWND; NULL while none shows it). Tests: hw_native_menu_adopt(m, owner) takes the native menu m (an
 * HMENU, then the back end's) as the game menu of Win16 window `owner`, placed as the model's would be, without w16's
 * model; hw_native_menu_adopt(NULL, 0) drops it and returns to the model's. */
void *hw_native_menu_window(void);
void hw_native_menu_adopt(void *m, uint16_t owner);
/* OPT-DISPLAY-NATIVE-WINDOWS-02/03 (docs/native-windows-record.md; game_windows.inc): the OS native windows subtype.
 * Admitted (PDISPLAY_CAN_NATIVE) only with the developer switch until its Options row (OPT-DISPLAY-NATIVE-WINDOWS-06):
 * the environment variable CIV64_NATIVE_WINDOWS=1 admits it in the run and makes it the run's subtype (never saved);
 * hw_set_native_windows_dev (tests) overrides the environment (-1: the environment again), read at hw_set_display.
 * In effect, every Win16 top-level window has a host window of its own over the stage (the civ64 window), following
 * the Win16 window at every show of the picture; a host window that cannot be made retires them all and the subtype
 * falls back to Simulated Windows 3.1 at the next host poll, the reason kept (hw_native_windows_failure, HW_GW_FAIL_*).
 * Tests: hw_native_windows_apply applies a snapshot as gw_sync would (0, or -1 refused or not in effect);
 * hw_native_windows lists the host windows (the count, at most max written); hw_native_windows_stats the counters;
 * hw_native_windows_fail_next(n) makes the n-th next host window fail to be made (1: the next one). */
struct PNWinSnap;
enum { HW_GW_FAIL_NONE = 0, HW_GW_FAIL_CLASS = 1, HW_GW_FAIL_CREATE = 2, HW_GW_FAIL_OVERFLOW = 3 };
typedef struct HwNativeWindow {
    uint16_t h16;
    uint32_t serial;
    int kind, chrome;                  /* pnwin.h PNWIN_KIND_*, PNWIN_CHROME_* */
    void *hwnd;
    int shown;                         /* the bridge shows it (the Win16 window shown, on the picture) */
    int visible;                       /* IsWindowVisible (0 also while the civ64 window is hidden or minimized) */
    int active;                        /* its caption drawn active */
    uint32_t style;                    /* the native style */
    struct { int32_t l, t, r, b; } view, cover;   /* the view rectangles: its client's source, the stage's part */
    int ncovered;
    int32_t extra_w, extra_l;          /* NW-09c: client pixels beside the view, extra_l of them left of it (Status as
                                          wide as the World Map, its panel centred) */
    int32_t outer_l, outer_t, outer_r, outer_b;   /* the outer rectangle last given (screen; 0 before shown) */
    int menu;                          /* NW-14: the native game menu is attached to it */
    int look;                          /* NW-10: its strip's look (pnwin.h PNWIN_LOOK_*) */
} HwNativeWindow;
typedef struct HwNativeWindowsStats {
    uint32_t created, destroyed, placed, orders, blits, syncs, failures, admission_changes;
    uint32_t inputs;                   /* 04: mouse messages of host windows delivered into the stage's path */
    uint32_t parts;                    /* 05: presses on native frame parts delivered as Win16 part presses */
    uint32_t refused;                  /* 05: presses on a part with no visible point (a beep) */
    uint32_t retries;                  /* 06: the player chose the subtype again after a fallback */
    uint32_t bands;                    /* NW-08: band pieces drawn from their source lines (pnwin_bands) */
    uint32_t scrolls;                  /* NW-08: native scroll bar input posted to the map window (w16_native_scroll) */
    uint32_t titles;                   /* NW-09: centred titles drawn (gw_title) */
    int on;                           /* the subtype in effect is OS native windows */
    int admission;                     /* the last pnwin_admit, -1 none yet */
} HwNativeWindowsStats;
void hw_set_native_windows_dev(int on);
/* OPT-DISPLAY-NATIVE-WINDOWS-06: the Options row "OS native": the player's choice (Windowed, OS native windows; after a
 * fallback in this run a retry), 0 when refused; and the row's state */
int hw_native_windows_choose(void);
enum {
    HW_GW_ROW_READY = 0,               /* can be chosen (and is shown when chosen) */
    HW_GW_ROW_NOT_BUILT = 1,           /* not in this build (no observer) */
    HW_GW_ROW_FELL_BACK = 2,           /* chosen, but the bridge failed in this run: Windows 3.1 shown; choosing retries */
    HW_GW_ROW_ELSEWHERE = 3,           /* in effect, not shown now: a screen that is not the map (the intro, the setup, the
                                          Birth view, a city screen, a report), windowless (NW-09: any graphics style) */
    HW_GW_ROW_PROFILE = 4              /* NW-09: in effect, not shown: the Amiga or Atari ST graphics (own layout); since
                                          NW-10 never given (their panels are host windows) */
};
int hw_native_windows_row(void);
int hw_native_windows_apply(const struct PNWinSnap *snap);
int hw_native_windows(HwNativeWindow *out, int max);
void hw_native_windows_stats(HwNativeWindowsStats *out);
int hw_native_windows_failure(void);
void hw_native_windows_fail_next(int n);
void hw_native_windows_reset_stats(void);
/* NW-08 (docs/native-windows-record.md 14): the game's map window that the stage is (pnwin_main of the last snapshot
 * applied): 1 with its Win16 handle and serial, 0 none; the stage's native scroll bars as last given (shown: the stage
 * has them; per bar SB_HORZ 0 / SB_VERT 1: on, the Win16 range, position and page); hw_native_windows_bars_sync runs
 * the pump's step that gives them (tests). A press on a bar (WM_NCLBUTTONDOWN, HTHSCROLL / HTVSCROLL) is followed by
 * the bridge without Windows' modal scroll loop (stats.scrolls counts what it posts). */
typedef struct HwNativeBar {
    int on;
    int16_t min, max, pos, page;
} HwNativeBar;
int hw_native_windows_main(uint16_t *h16, uint32_t *serial);
int hw_native_windows_bars(HwNativeBar *horz, HwNativeBar *vert);
void hw_native_windows_bars_sync(void);
/* FORUM-63 (tests): the compact strip below the frame's own top part, as before Windows 10 (game_windows.inc gw_thick):
 * 1 on, 0 off, -1 the system's again; the host windows take it when they are placed next (a new snapshot's size) */
void hw_native_windows_thick(int on);
/* NW-09 (docs/native-windows-record.md 15): a captioned host window's title (no icon; its text centred, drawn by the
 * bridge over the native caption, whose own text and icon are hidden): 1 with the title's window, its rectangle (screen)
 * and state, 0 when host window `hwnd` has none (not captioned, not shown, or the theme cannot hide the caption's text:
 * the native left-aligned text then stays); the theme given to the stage's native scroll bars (-1 none: no bars, 0 the
 * system's default visual style, 1 DarkMode_Explorer); the magnetic edges' threshold (screen pixels at the stage's DPI),
 * the last snap (the edges, PNWIN_EDGE_*, and the offsets), and the counters */
typedef struct HwNativeTitle {
    void *title;
    int32_t l, t, r, b;                /* the title's rectangle as drawn (screen) */
    int active, hidden_text;           /* drawn active; the caption's own text and icon hidden */
    uint32_t color;                    /* the text's colour (0x00BBGGRR) and its opacity 0..255 */
    int opacity;
    int32_t text_w;                    /* the text's width (pixels) */
    int compact;                       /* NW-09b: the compact strip (title is the host window itself) */
    int32_t cap;                       /* its height (pixels) */
    uint32_t bg;                       /* its background (0x00BBGGRR) */
    int close_state;                   /* its close button: 0 normal, 1 under the pointer, 2 pressed */
} HwNativeTitle;
int hw_native_windows_title(void *hwnd, HwNativeTitle *out);
int hw_native_windows_bars_theme(void);
typedef struct HwNativeSnapStats {
    uint32_t snaps;                    /* drag points moved by a snap */
    int32_t threshold;
    int edges;                         /* the last snap's edges and offsets */
    int32_t dx, dy;
} HwNativeSnapStats;
void hw_native_windows_snap_stats(HwNativeSnapStats *out);
/* NW-09e: the move/size outline of a frameless window: hw_native_windows_track gives the outline as w16's loop would
 * (w16_native_track_fn: Win16 window h16, on, its rectangle at the start and the outline's now, screen l, t, r, b);
 * hw_native_windows_outline: 1 and the outline's rectangle (screen) while it shows, else 0; *draws its pictures drawn */
void hw_native_windows_track(uint16_t h16, int on, const int16_t r0[4], const int16_t cur[4]);
int hw_native_windows_outline(int32_t out[4], uint32_t *draws);
/* NW-10 (docs/native-windows-record.md 16): the Amiga and Atari ST panels (World Map [0], Status [1]) as host windows
 * of their own (PNWIN_KIND_PANEL, moved by the host). Their places: set (moved by the player), the client's origin from
 * the stage's client origin (screen pixels), docked to the play area's right / bottom edge; get / set (set places them
 * again at once); the civ64.cfg value "native_panels" ("x,y,flags;x,y,flags", flags 1 right, 2 bottom, "-" unset):
 * _text 1 with it when a place is set, 0 none; _parse 1 when understood (and set), 0 otherwise (nothing changes). The
 * counters: renders, the drag's state and its moves, drops and cancels, the panels' host windows. */
typedef struct HwNativePanelPlace {
    int set;
    int32_t x, y;
    int dock_r, dock_b;
} HwNativePanelPlace;
typedef struct HwNativePanelStats {
    int panels;                        /* the snapshot in effect is the panels' */
    int native_panels, panels_active;  /* present_native_panels(), present_panels_active() */
    uint32_t renders;
    int drag_on;
    uint32_t moves, drops, cancels;
    void *hwnd[2];
} HwNativePanelStats;
void hw_native_windows_panels_get(HwNativePanelPlace out[2]);
void hw_native_windows_panels_set(const HwNativePanelPlace in[2]);
int hw_native_windows_panels_text(wchar_t *out, int cap);
int hw_native_windows_panels_parse(const wchar_t *v);
void hw_native_windows_panel_stats(HwNativePanelStats *out);
/* Extension UX3 (the user's direction of 2026-10-16 about 10:21): called with the item's new state (1
 * checked: 4:3) when the player chooses "4:3 aspect ratio for 320 x 200 screens" in the system menu,
 * before the settings hook; only that choice calls it (hw_set_presentation, the start and the other
 * items never do).  civ64 writes the key aspect_4_3 only after it (civ64_cfg.h); NULL: none. */
void hw_set_aspect_hook(void (*fn)(int four_three));
/* Extension A43: likewise for Display's "4:3 aspect ratio for 320 x 200 DOS gameplay" (the aspect bit
 * PRESENT_ASPECT_PLAY, scale.h); civ64 writes the key aspect_play_4_3 only after it. */
void hw_set_aspect_play_hook(void (*fn)(int four_three));
/* Extension CRT (the user's request of 2026-10-17; present.h present_set_crt): Display's "CRT scanlines" (SC 0x1130,
 * check, below the filters).  hw_set_crt: the state at start (civ64: --crt, else the settings key crt_scanlines) and
 * tests, no hook; the player's choice calls the hook with the new state, then the settings hook. */
void hw_set_crt(int on);
/* Extension AMS (the user's request of 2026-10-17; docs/ext-AMS-record.md): the alternative music and sound effects.
 * hw_alt_sound_name(i): the i-th of the 24 wave files of the Windows game (lower case; NULL outside 0..23);
 * hw_alt_sound_index: a name's index ignoring ASCII case, or -1.  hw_set_alt_sound(i, wav, size): the replacement of
 * name i (borrowed bytes of a valid WAV file, kept alive by the caller; NULL: none).  hw_set_alt_sounds(on): the
 * window menu's top-level "Alternative music/soundfx" (SC 0x1140, check, below Graphics, grayed without any
 * replacement); on only with a replacement; gives the new state.  While on, host_play_sound plays a name's
 * replacement from memory instead of the game's file (any name without one: the game's file).  The player's choice
 * calls the hook with the new state, then the settings hook.  hw_alt_sounds_played: replacements played (tests). */
const char *hw_alt_sound_name(int i);
int hw_alt_sound_index(const char *name);
void hw_set_alt_sound(int i, const uint8_t *wav, uint32_t size);
/* OPT-AUDIO-CUSTOM-02 (2026-10-29): why name i of the loaded Custom pack is or is not replaced, for the Options
 * dialog's coverage list.  civ64 (civ64_locate.c ams_load) gives each of the 24; MISSING is the default. */
enum { HW_ALT_MISSING = 0, HW_ALT_LOADED = 1, HW_ALT_NOT_WAV = 2, HW_ALT_TOO_LARGE = 3, HW_ALT_UNREADABLE = 4,
       HW_ALT_TWICE = 5 };
void hw_set_alt_sound_reason(int i, int reason);
int hw_alt_sound_reason(int i);
int hw_alt_sounds_available(void);
int hw_set_alt_sounds(int on);
int hw_alt_sounds(void);
uint32_t hw_alt_sounds_played(void);
void hw_set_alt_sounds_hook(void (*fn)(int on));
/* OPT-AUDIO-CORE-01..04 (present/paudio.h, docs/audio-core-record.md): the audio source.
 * hw_set_audio_source(source): the player's choice (PAUDIO_*); the source in effect is it when ready
 * (hw_audio_ready gives PAUDIO_READY), else Windows; it is given back, and applies from the next sound (a playing
 * or paused one keeps its bytes).  hw_audio_source: the source in effect; hw_audio_intent: the choice.  The AMS calls
 * above are the Custom source's: hw_set_alt_sounds(on) chooses Custom or Windows, hw_alt_sounds is Custom in effect.
 * Readiness: Windows always; Custom built in, its media any replacement; another source built while a player is
 * registered, its media as registered.
 * The player of a source other than Windows and Custom (hw_set_audio_player; NULL clip: none): clip(ctx, e, &wav, &n,
 * &own) gives event e's sound (0..23, paudio.h) as a RIFF WAVE file in memory: 0, with *own the malloc'd block that
 * holds it when made for this play (the host frees it when the sound ends, is stopped or replaced) or NULL when the
 * bytes stay the player's for the run.  -1: no sound for e (*own NULL); the game's own file plays, the one fallback.
 * hw_audio_events(source): the sounds a source gave (tests; quiet mode counts them too).
 * hw_set_audio_hook: called with the source in effect after the player's choice (the Options rows, the command
 * 0x1140), before the AMS hook and the settings hook. */
int hw_set_audio_source(int source);
int hw_audio_source(void);
int hw_audio_intent(void);
int hw_audio_ready(int source);
typedef int (*HwAudioClip)(void *ctx, int e, const uint8_t **wav, uint32_t *n, uint8_t **own);
void hw_set_audio_player(int source, HwAudioClip clip, void *ctx, int media);
/* OPT-AUDIO-IBM-04 (docs/dos-audio-ibm-record.md 6): the player of a source that plays as a stream (DOS IBM: its
 * driver on the DOS clock), in place of a clip player (a source has one; NULL render or event: none).  While the
 * source is in effect the host pulls render(ctx, pcm, frames): the next frames samples of 16-bit mono PCM at rate
 * (8000..192000), the count made (the rest is silence), on a thread of its own; and gives it the game's sound ids
 * with event(ctx, id).  The host serialises the two.  The host pause pauses the stream (no pull: the player's clock
 * stops); a change of source stops it and gives the player 0 (the stop).  While a streaming source is in effect
 * host_play_sound plays nothing.  Readiness: built while registered, its media as registered.
 * hw_audio_sound_id(id): a raw sound id of the game's PlaySoundEffect after the core's gates (civ64's observer
 * listener; present/dos/pdos_audio.h), to the streaming source in effect, else nothing; hw_audio_events counts it.
 * hw_audio_streaming: the source whose device plays now, -1 none (always -1 in quiet mode); hw_audio_stream_paused:
 * 1 while the host pause holds it.  Tests: hw_set_audio_stream_device(1) opens the device in quiet mode too. */
typedef size_t (*HwAudioRender)(void *ctx, int16_t *pcm, size_t frames);
typedef void (*HwAudioEvent)(void *ctx, int id);
void hw_set_audio_stream(int source, HwAudioRender render, HwAudioEvent event, void *ctx, uint32_t rate, int media);
void hw_audio_sound_id(int id);
int hw_audio_streaming(void);
int hw_audio_stream_paused(void);
void hw_set_audio_stream_device(int on);
uint32_t hw_audio_events(int source);
void hw_set_audio_hook(void (*fn)(int source));
void hw_set_crt_hook(void (*fn)(int on));
/* 1:1 (the user's requests of 2026-10-25; present.h present_set_one_to_one): Display's "1:1 pixels in gameplay"
 * (SC 0x1150, check, below Fit to window).  hw_set_one_to_one: the state at start (civ64: the settings key
 * one_to_one) and tests, no hook; the player's choice calls the hook with the new state, then the settings hook. */
void hw_set_one_to_one(int on);
void hw_set_one_to_one_hook(void (*fn)(int on));
/* MODERN-47 (the user's request of 2026-11-09; present.h present_set_popup_scale): the Options dialog's "Draw popup
 * content at" 1x, 2x, 3x under "Original pixel density (1:1)".  hw_set_popup_scale: the factor at start (civ64: the
 * settings key popup_scale) and tests, no hook; the player's choice calls the hook with the new factor, then the
 * settings hook. */
void hw_set_popup_scale(int n);
void hw_set_popup_scale_hook(void (*fn)(int n));
/* MODERN-56 (the user's request of 2026-11-14; present.h present_set_tool_scale): the Options dialog's "Draw World Map
 * and Status Windows at" 1x, 2x, 3x under "Draw popup content at".  hw_set_tool_scale: the factor at start (civ64: the
 * settings key tool_scale) and tests, no hook; the player's choice calls the hook with the new factor, then the
 * settings hook. */
void hw_set_tool_scale(int n);
void hw_set_tool_scale_hook(void (*fn)(int n));
/* the factors the current cursor was last made at: the game's cursor at the visible layout's cursor
 * factors, a profile's own pointer at present_pointer_factors (extension UX1) */
void hw_cursor_factors(int *kx, int *ky);
void *hw_cursor(void);                 /* the HCURSOR shown in the client (NULL: hidden or none) */
/* Extension CUR1 (present.h present_menu_at): the Windows graphics' menu bar and open drop-down menus show the
 * game's torch cursor (made at the game cursor's factors), also during the window's capture and while a menu is
 * open.  hw_menu_cursor: that HCURSOR (NULL: the game's cursor 129 not seen yet); hw_menu_cursor_shown: 1 when the
 * back end last showed it for a menu area (the tests). */
void *hw_menu_cursor(void);
int hw_menu_cursor_shown(void);

/* Extension UX1 (the user's direction of 2026-10-15 about 14:03 UTC; FIDELITY F112 reversed for the
 * close button and Alt+F4): the host's exit.  The caption's close button and the system menu's last
 * item "Exit Sid Meier's Civilization 64bit" (SC_CLOSE, "Alt+F4" as its accelerator text; extension HM:
 * its text "Close"), Alt+F4 on
 * the host window (the arrival stage's chord, PI_CMD_CLOSE) and a WM_CLOSE from elsewhere (Task
 * Manager's End task) all take one path: hw_exit_decide for the state now.
 *   HW_EXIT_NOW     civ64 ends at once: host_exit(0) (F111's settings and placement written, the
 *                   debug log, the files closed, no more game code, never a save);
 *   HW_EXIT_ASK     the warning, a modal box captioned "Sid Meier's Civilization 64bit" with
 *                   "Exit Anyway" and "Cancel" (the default and Escape's answer); Exit Anyway as
 *                   HW_EXIT_NOW, Cancel returns to the game with nothing changed;
 *   HW_EXIT_IGNORE  nothing (a host box is already open; an unknown state or request).
 * States: HW_IN_SETUP before the game window (intro, title, Birth, setup screens), HW_IN_GAME from
 * the game window's opening (host_game_screen, which w16 calls once per run at WdwMapOpen, the
 * moment F105/F110's game screen starts) until civ64 exits, HW_IN_HOST_BOX while one of the back
 * end's modal boxes is open (the About box, the warning, a host message, the file choice, the
 * overwrite question, "Locate DOS files...").  Pure. */
enum { HW_QUIT_SYSCOMMAND = 0, HW_QUIT_ALT_F4 = 1, HW_QUIT_WM_CLOSE = 2 };
enum { HW_IN_SETUP = 0, HW_IN_GAME = 1, HW_IN_HOST_BOX = 2 };
enum { HW_EXIT_NOW = 0, HW_EXIT_ASK = 1, HW_EXIT_IGNORE = 2 };
int hw_exit_decide(int state, int request);
int hw_exit_state(void);               /* the state now (HW_IN_*) */
/* Tests: in quiet mode the warning is not shown; its answer is this one (1 Exit Anyway, 0 Cancel,
 * the default).  hw_exit_asks: warnings asked so far (shown or answered in quiet mode). */
void hw_set_exit_answer(int exit_anyway);
uint32_t hw_exit_asks(void);
/* The texts (tests pin them): 0 the warning's caption, 1 its message, 2 and 3 its buttons, 4 the
 * system menu's item (extension HM: "&Close\tAlt+F4"); NULL for another part. */
const wchar_t *hw_exit_text(int part);

/* Extension TLD: the back end's own modal boxes and loops (the window menu's opening, a move or size, the exit
 * warning, the profile chord's refusal) first have w16 show the output the game drew since the last present
 * (w16_present_view, host.h); the number of those requests so far (tests). */
uint32_t hw_view_flushes(void);

/* Extension UX4 (begin; the user's LP-5 remark of 2026-10-16: "relevant dialog boxes does not follow system
 * theme i.e. dark mode"): civ64's own message box, MessageBoxW's call in the colour preference's mode (F109,
 * as the exit warning): owner (an HWND or NULL), text, caption and type as MessageBoxW; MB_OK ..
 * MB_CANCELTRYCONTINUE, MB_ICONHAND, _QUESTION, _EXCLAMATION or _ASTERISK, MB_DEFBUTTON1..4 and MB_TASKMODAL;
 * any other flag, or a dialog that cannot be made, is the system's MessageBoxW.  The answer as MessageBoxW's
 * (IDOK .. IDCONTINUE).  Escape and the close box answer IDCANCEL when the box has Cancel, IDOK in an MB_OK
 * box, and nothing in MB_YESNO and MB_ABORTRETRYIGNORE boxes (the close box grayed).  The labels are
 * Windows' own (MB_GetString).  Quiet mode (tests): no box; the text to stderr (hw_messages counts it) and
 * the default button's answer.  host_message, host_confirm_overwrite and civ64_locate.c's boxes use it. */
int hw_message_box(void *owner, const wchar_t *text, const wchar_t *caption, unsigned type);
/* Tests: the same box hidden and modeless (never shown): its HWND, or NULL for a type hw_message_box gives
 * to MessageBoxW; hw_box_answer: its answer once a button, Enter or Escape chose one, else 0; hw_box_close
 * destroys it.  The icon is the static control HW_BOX_ICON, the text HW_BOX_TEXT, the buttons have their
 * answers as control IDs. */
enum { HW_BOX_ICON = 221, HW_BOX_TEXT = 222 };
void *hw_box_open(const wchar_t *text, const wchar_t *caption, unsigned type);
int hw_box_answer(void *box);
void hw_box_close(void *box);
/* extension UX4 (end) */
/* --dump-presented: an existing directory for presented-NNNNN.bmp (NULL or "": none); 0 or -1 */
int hw_set_presented_dir(const wchar_t *dir);
uint32_t hw_presented(void);           /* presented frames written */
uint32_t hw_ticks_dumped(void);        /* tick-NNNNN.bmp written (extension D3; draft A 7.3) */
/* Tests: quiet 1 = no dialog and no sound ever (host_message to stderr, file choices cancelled,
 * sounds and beeps only counted: hw_sounds). */
void hw_set_quiet(int quiet);
uint32_t hw_sounds(void);
/* Extension PAU1 (the user's report of 2026-10-22 about 13:10 UTC; docs/ext-PAU1-record.md): the host pause.  The
 * window menu's loop (WM_ENTERMENULOOP..WM_EXITMENULOOP), the move or size loop (WM_ENTERSIZEMOVE..WM_EXITSIZEMOVE)
 * and the back end's own boxes (About, the exit warning, Locate DOS files..., host_message) pause the game: host_now_us
 * stands still and leaves the paused span out afterwards (so the emulated clock, its timers and the presentation's
 * clocks never see it), and the sound playing pauses and resumes where it was.  hw_pause_begin/hw_pause_end nest (the
 * outermost pair counts; an unpaired end is ignored); hw_paused: 1 while paused; hw_paused_us: the paused time so far;
 * hw_pauses: outermost pauses so far.  The game's own menus and dialogs never pause. */
void hw_pause_begin(void);
void hw_pause_end(void);
int hw_paused(void);
uint64_t hw_paused_us(void);
uint32_t hw_pauses(void);
/* PAU1: an asynchronous sound plays through waveOut so that it can pause.  hw_wav_parse: a RIFF WAVE file's "fmt "
 * chunk (offset, length >= 16) and "data" chunk (offset, length cut to the bytes there): 0, or -1 (not one).
 * Tests: hw_sound_test plays a WAV's bytes (borrowed) whatever the quiet mode: 1 playing, 0 no device or refused;
 * hw_sound_stop stops it; hw_sound_paused: 1 while the pause holds it; hw_sound_pauses: pauses applied to a sound. */
int hw_wav_parse(const uint8_t *b, uint32_t n, uint32_t *fmt_off, uint32_t *fmt_len, uint32_t *data_off,
                 uint32_t *data_len);
int hw_sound_test(const uint8_t *wav, uint32_t n);
void hw_sound_stop(void);
int hw_sound_paused(void);
uint32_t hw_sound_pauses(void);
uint32_t hw_messages(void);            /* quiet mode: host messages written to stderr (D3) */
void *hw_window(void);                 /* the HWND (NULL before hw_create_window) */

/* Tests: a host message, as the window procedure would see it, and the conversions. */
intptr_t hw_window_message(unsigned message, uintptr_t wParam, intptr_t lParam);
int hw_char_1252(unsigned wc);         /* the Windows-1252 byte of a UTF-16 unit, -1: none */
uint32_t hw_dropped_chars(void);       /* characters without a 1252 code, dropped */
const uint32_t *hw_pixels(void);       /* the client's picture, BGRX pixels (top-down; hw_view_size) */
void hw_view_size(int *cw, int *ch);   /* the client picture's size (0 x 0: none) */
int hw_valid_relpath(const char *rel); /* 1: a relative path the file services accept */
/* --dump-frames: an existing directory for frame-NNNNN.bmp of every present (NULL or "": none).
 * 0, or -1 when it is not an existing directory or its name is too long. */
int hw_set_dump_dir(const wchar_t *dir);
uint32_t hw_frames(void);              /* presents so far */
/* 1 when `dir` names the original game directory (ends in \original\CIVWIN, any case) */
int hw_refused_dir(const wchar_t *dir);

/* The entry of dir named `name` ignoring ASCII case, a folder (want_dir) or a file: 1 and its path
 * (dir\entry, at most n characters with the NUL) in out; of several (a case-sensitive folder) the
 * ordinal smallest name; 0 when there is none (phase R's lookup and the DOS read service). */
int hw_find_name(const wchar_t *dir, const char *name, int want_dir, wchar_t *out, size_t n);
/* The DOS source of host_dos_read (extension D2; ext-d1-draft-E.md E.3.2): `from` is phase R's
 * dos_from (an absolute folder, or the ZIP's path); with `zip` set, the ZIP's bytes (borrowed, kept
 * alive by the caller, already validated by phase R) and the folder of its one civ.exe is the
 * source.  NULL or "": none.  0, or -1 (then no source). */
int hw_set_dos_source(const wchar_t *from, const uint8_t *zip, uint32_t zip_size);

/* ---- FORUM-63 (state63; docs/forum-63-record.md "state63"): Save States, the host's part ----
 * Five slots (the window menu's "Save State" and "Load State" submenus; Ctrl+F1..F5 saves, Ctrl+Shift+F1..F5 loads).
 * The host only routes: civ64 (win64/civ64_state.inc) does the work through these hooks, all called on the window's
 * thread:  command(load, slot): the player's menu item or shortcut (slot 1..5);  label(slot, out, max): the slot's
 * description for the menus, 1 used, 0 empty (out: "empty");  chooser(save, name): asked first by host_choose_file,
 * 1 answered with the 8.3 name, 0 answered "cancelled", -1 not a Save State's chooser (the player's own Load or Save:
 * the slot screen or the dialog as before);  poll(): at every host_poll_event (the game's input-taking syncs).
 * The files named STATE0..STATE5 with any extension (hw_state_slot) live in the state folder (hw_set_statedir:
 * Save\States), never in the save folder itself, so the player's Load and Save lists do not show them. */
#define HW_STATE_SLOTS 5
typedef struct HwStateHooks {
    void (*command)(int load, int slot);
    int (*label)(int slot, wchar_t *out, int max);
    int (*chooser)(int save, char name[13]);
    void (*poll)(void);
} HwStateHooks;
void hw_set_state_hooks(const HwStateHooks *h);    /* NULL: none (the menus' items stay, grayed) */
int hw_set_statedir(const wchar_t *dir);           /* 0, or -1 (too long); "" or NULL: none */
int hw_state_slot(const char *rel);                /* STATEn.ext (any case): n 0..5 (0: the save in progress), else -1 */
int hw_state_path(const char *rel, wchar_t *out, size_t n);   /* rel in the state folder: 0, or -1 */
/* the shortcut of a key press: slot 1..5 for save, -(slot) for load, 0 none (vk a virtual key, ctrl and shift down) */
int hw_state_shortcut(unsigned vk, int ctrl, int shift);
void hw_state_quiet(int on);                       /* 1: the game's sounds and the streams are silent (a restore) */
void hw_state_reveal(void);                        /* the window created hidden is shown now, in front */
void hw_state_leave(int code);                     /* ends the process at once: no settings written, sounds stopped */
/* ---- FORUM-63 (state63) end ---- */

#endif /* CIV_HOST_WIN32_H */
