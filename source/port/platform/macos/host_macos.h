/*
 * host_macos.h - the macOS back end's services for the program shell (unit MAC1, docs/verify/BRIEF-mac.md): the
 * counterpart of platform/win32/host_win32.h.  host_macos.m implements every service of platform/w16/host.h for
 * the macOS civ64 over AppKit, Core Animation and AVFoundation, plus these.
 *
 * Paths are UTF-8 (the Win32 back end's are UTF-16); the game's own strings stay Windows-1252 (host.h).
 * Message-box types and answers use the Win32 values, so the shell's logic reads as civ64's.
 *
 * Threads: one, as the Win32 back end's.  The emulated program runs on the main thread; AppKit's events are taken
 * from the queue at the game's polls and waits (host_poll_event, host_present, host_sleep_until_us), as Win32's
 * messages are.  Modal boxes, the menus' tracking and a window's live resize run AppKit's own loops on that thread:
 * the game waits meanwhile, and PAU1's pause keeps its clock and sound still (hm_pause_begin / hm_pause_end).
 */
#ifndef CIV_HOST_MACOS_H
#define CIV_HOST_MACOS_H

#include <stddef.h>
#include <stdint.h>

#include "../../present/pdisplay.h"

/* MessageBox types, icons and answers (Win32's values) */
enum { HM_MB_OK = 0x0u, HM_MB_OKCANCEL = 0x1u, HM_MB_YESNOCANCEL = 0x3u, HM_MB_YESNO = 0x4u,
       HM_MB_ICONHAND = 0x10u, HM_MB_ICONQUESTION = 0x20u, HM_MB_ICONEXCLAMATION = 0x30u,
       HM_MB_ICONASTERISK = 0x40u };
enum { HM_IDOK = 1, HM_IDCANCEL = 2, HM_IDYES = 6, HM_IDNO = 7 };

/* The application: NSApplication, its menus and its delegate, before any window or box (the shell's first call;
 * the start-up's messages need it).  Idempotent. */
void hm_init_app(void);

/* A message box over the window (or alone before it exists): text and caption UTF-8; the answer HM_ID*.  Modal;
 * it pauses the game (PAU1) and a close request meanwhile is ignored (UX1), as hw_message_box's boxes. */
int hm_message_box(const char *text, const char *caption, unsigned type);

/* A file or folder of the player's choice (NSOpenPanel): kind 0 the Windows game (a folder, civ.exe or a ZIP),
 * 1 the DOS game (a folder, CIV.EXE or a ZIP), 2 the alternative sounds (a folder, a WAV file or a ZIP); 1 with
 * the UTF-8 path in out, 0 cancelled. */
int hm_pick(const char *title, int kind, char *out, size_t n);

/* ---- files of the data directory (host.h) and the DOS source ---- */
int hm_set_datadir(const char *dir);
/* 1 when the folder is the original installation, which civ64 never runs in (a path ending in
 * /original/CIVWIN, ASCII case ignored); win64's hw_refused_dir */
int hm_refused_dir(const char *dir);
/* the entry of dir named `name` ignoring ASCII case, a folder (want_dir) or a file: 1 and its path in out (of
 * several, the byte-wise smallest name); 0 when there is none (hw_find_name) */
int hm_find_name(const char *dir, const char *name, int want_dir, char *out, size_t n);
/* the DOS version's files (a folder, or a ZIP in memory that the caller keeps): 0, or -1 (hw_set_dos_source) */
int hm_set_dos_source(const char *from, const uint8_t *zip, uint32_t zip_size);
/* --dump-frames / --dump-presented: an existing directory (empty: none); 0, or -1 */
int hm_set_dump_dir(const char *dir);
int hm_set_presented_dir(const char *dir);
/* The player's own VGA system font (decision 3 of BRIEF-mac.md): vgasys.fon in the data directory, else next to
 * the application; read by host_system_font.  Without it w16 uses the first face of civfonts.fon (FIDELITY F88). */

/* ---- the window ---- */
/* the remembered placement (an NSWindow frame string, mac_cfg.h's key window_mac) for the first window, unless
 * --window or --scale gives the first size; maximized: zoomed */
void hm_set_placement(const char *frame, int maximized);
/* the windowed placement now (in full screen: the one it returns to): 1 with the frame string, else 0 */
int hm_placement(char *frame, size_t n, int *maximized);
/* the window: the first client size 640k x 480k device pixels (scale k, 0: the largest k <= 8 that fits the
 * screen), or cw x ch device pixels; then full screen when asked.  0, -1 (the picture) or -2 (the window) */
int hm_create_window(int scale, int cw, int ch, int fullscreen);
void hm_set_fullscreen(int on);
int hm_fullscreen(void);
void *hm_window(void);                  /* the NSWindow (owner of the shell's boxes), NULL before it exists */

/* ---- the presentation's settings and the app menu (the Windows window menu's items, the user's decision of
 * 2026-10-20: merged into the app menu "civ64") ---- */
void hm_set_presentation(int policy, int filter, int aspect);
void hm_update_menu(void);
int hm_start_profile(int profile);
void hm_set_crt(int on);
/* 1:1 (unit ONE, the user's requests of 2026-10-25; present.h present_set_one_to_one): Display's "1:1 Pixels in
 * Gameplay" (check, below Fit to Window).  hm_set_one_to_one: the state at start (the key one_to_one), no hook; the
 * player's choice calls the hook with the new state, then the settings hook. */
void hm_set_one_to_one(int on);
void hm_set_wheel_zoom(int on);
int hm_set_windowless(int on);
void hm_set_settings_hook(void (*fn)(void));
/* OPT-STATE-003 (host_win32.h hw_set_settings_saved): the outcome of the settings hook's last save, which the Options
 * window's footer shows ("Retry save" while UNSAVED); civ64 sets it after each write of civ64.cfg */
enum { HM_SETTINGS_SAVED = 0, HM_SETTINGS_UNSAVED = 1, HM_SETTINGS_NO_FILE = 2 };
void hm_set_settings_saved(int state);
int hm_settings_saved(void);
void hm_set_profile_hook(void (*fn)(int profile));
void hm_set_zoom_hook(void (*fn)(int level));
void hm_set_wheel_hook(void (*fn)(int on));
void hm_set_aspect_hook(void (*fn)(int four_three));
void hm_set_aspect_play_hook(void (*fn)(int four_three));
void hm_set_crt_hook(void (*fn)(int on));
void hm_set_one_to_one_hook(void (*fn)(int on));
void hm_set_windowless_hook(void (*fn)(int on));
void hm_set_locate_hook(void (*fn)(void));
void hm_set_amiga_locate_hook(void (*fn)(void));
void hm_set_atari_locate_hook(void (*fn)(void));
void hm_set_dos_present_hook(int (*fn)(void));

/* ---- the graphics styles (host_win32.c player_profile / player_dos; host_options.inc's Graphics cards) ----
 * The styles of the app menu's Graphics submenu, and of a later Options dialog's cards: each a graphics profile, the
 * three DOS styles the DOS profile's drivers (MODERN-52: instances running from the start, switched live).
 * hm_graphics_state(style): HM_GFX_* bits: READY (its profile registered and, for a DOS style, its driver in use this
 * run), CHOSEN (the style to come: present_profile_to_come, for DOS with present_dos_driver_to_come), SHOWN (shown
 * now: present_profile_visible, for DOS with present_dos_driver_shown).
 * hm_graphics_choose(style): the player's choice, as the Windows commands SC_CIV_PROF_*: the request (applied at the
 * next tick), the profile hook and, for a DOS style, the DOS driver hook first; a refusal shows the run's one message
 * or beeps.  1 requested or already the style to come, 0 refused.  Modern and Custom are not styles of this list
 * (another unit's): hm_set_profile_cycle_hook lets that unit take the switch chord's step first.
 * hm_set_dos_driver_hook: called with the driver (0 VGA, 1 EGA, 2 PC-98) before the profile hook (civ64: the keys
 * graphics and dos_graphics).
 * hm_set_profile_cycle_hook: called first by the switch chord and Switch Graphics (PRESENT_PROFILE_TOGGLE); 1 when it
 * took the step itself (nothing more is done), 0 to let the profiles' cycle run (host_win32.c g_custom.cycle). */
enum { HM_GFX_WINDOWS = 0, HM_GFX_DOS_VGA, HM_GFX_DOS_EGA, HM_GFX_AMIGA, HM_GFX_ATARI_ST, HM_GFX_PC98, HM_GFX_SNES,
       HM_GFX_STYLES };
enum { HM_GFX_READY = 1, HM_GFX_CHOSEN = 2, HM_GFX_SHOWN = 4 };
int hm_graphics_state(int style);
int hm_graphics_choose(int style);
void hm_set_dos_driver_hook(void (*fn)(int driver));
void hm_set_profile_cycle_hook(int (*fn)(void));
/* GAMEDATA-61: an edition's files chosen for the next start (mac_locate.h MAC_ED_*: Windows, DOS, Amiga, Atari ST,
 * PC-98, SNES, the custom sounds), through the hook civ64 sets (mac_locate_edition_choose); the game paused
 * meanwhile.  1 copied into GameData, 0 cancelled, refused or no hook. */
int hm_edition_choose(int ed);
void hm_set_edition_locate_hook(int (*fn)(int ed));

/* ---- the display model (OPT-DISPLAY-MODEL-01..03, present/pdisplay.h; host_win32.c hw_set_display) ----
 * The axes: the play style (Windowed / Windowless), the windowed subtype (Simulated Windows 3.1, Simulated Apple
 * System 7; OS native windows are not built on macOS: hm_native_windows_row gives HM_GW_ROW_NOT_BUILT and the subtype
 * falls back to Windows 3.1 in effect), and the OS native game menu.
 * hm_set_display: the start's intent (civ64.cfg's keys; unknown: the PDISPLAY_BAD_* keys not understood), shown at
 * once, no hook.  hm_display: the intent and the axes in effect; 1 while a change waits for the emulated capture to be
 * let go (applied at the next boundary of the pump).  hm_display_unknown: the PDISPLAY_BAD_* keys not yet replaced.
 * The player's choices, each one transition (pdisplay_request), then the hooks of the axes that changed (windowless,
 * subtype, native menu) and the settings hook; 0 refused:
 *   hm_display_choose_style(windowless)  Windowed (0) or Windowless (1), the subtype kept;
 *   hm_display_choose_subtype(subtype)   Windowed with PDISPLAY_WIN31 or PDISPLAY_SYSTEM75 (the Options rows);
 *   hm_display_choose_native_menu(on)    the OS native menu: the in-window bar removed while the Windows graphics show
 *                                        (w16_native_menu_want) and the menu opened from the keyboard (Alt, F10,
 *                                        Alt+letter) as a pop-up NSMenu; the macOS menu bar mirrors it either way.
 * hm_native_menu_shown: 1 while w16 has applied the native menu (no bar drawn in the window).
 * hm_set_windowless: the start's or a test's play style (hm_set_display with the style changed). */
enum { HM_GW_ROW_READY = 0, HM_GW_ROW_NOT_BUILT = 1 };
void hm_set_display(const PDisplayAxes *intent, int unknown);
int hm_display(PDisplayAxes *intent, PDisplayAxes *effective);
int hm_display_unknown(void);
int hm_display_choose_style(int windowless);
int hm_display_choose_subtype(int subtype);
int hm_display_choose_native_menu(int on);
int hm_native_windows_row(void);
int hm_native_menu_shown(void);
void hm_set_subtype_hook(void (*fn)(int subtype));
void hm_set_native_menu_hook(void (*fn)(int on));

/* ---- MODERN-47 / MODERN-56: the 1:1 popup and tool-window factors (present_set_popup_scale / _tool_scale) ----
 * hm_set_popup_scale / hm_set_tool_scale: the start's factor (1..3), no hook.  hm_choose_popup_scale /
 * hm_choose_tool_scale: the player's choice (Display's Popup Scale and Tool Window Scale submenus, the Options
 * rows; they apply while 1:1 does): the factor, its hook, the settings hook.  The state: present_popup_scale(),
 * present_tool_scale(), enabled while present_one_to_one(). */
void hm_set_popup_scale(int n);
void hm_set_tool_scale(int n);
void hm_choose_popup_scale(int n);
void hm_choose_tool_scale(int n);
void hm_set_popup_scale_hook(void (*fn)(int n));
void hm_set_tool_scale_hook(void (*fn)(int n));

/* ---- extension AMS: the alternative music and sound effects (hw_alt_*) ---- */
#define HM_ALT_N 24
const char *hm_alt_sound_name(int i);
int hm_alt_sound_index(const char *name);
void hm_set_alt_sound(int i, const uint8_t *wav, uint32_t size);   /* borrowed bytes, kept alive by the shell */
int hm_alt_sounds_available(void);
int hm_set_alt_sounds(int on);                 /* Custom (on) or Windows: hm_set_audio_source's */
int hm_alt_sounds(void);                       /* Custom in effect */
void hm_set_alt_sounds_hook(void (*fn)(int on));
/* OPT-AUDIO-CUSTOM-02: why name i has no replacement (host_win32.h's HW_ALT_*); a replacement given counts as
 * loaded.  hm_alt_sounds_played: replacements played (tests). */
enum { HM_ALT_MISSING = 0, HM_ALT_LOADED = 1, HM_ALT_NOT_WAV = 2, HM_ALT_TOO_LARGE = 3, HM_ALT_UNREADABLE = 4,
       HM_ALT_TWICE = 5 };
void hm_set_alt_sound_reason(int i, int reason);
int hm_alt_sound_reason(int i);
uint32_t hm_alt_sounds_played(void);

/* ---- OPT-AUDIO-CORE-01..04 (present/paudio.h; host_win32.h's hw_*audio*): the audio sources ----
 * hm_set_audio_source(source): the source asked for (PAUDIO_*); the source in effect is it when ready
 * (hm_audio_ready gives PAUDIO_READY), else Windows; given back.  No hook is called (the start's setting).
 * hm_audio_choose(source): the player's choice (the app menu's Audio items; a later Options dialog's rows): taken
 * only when the source is ready, then the audio hook, the AMS hook and the settings hook; gives the source in effect.
 * hm_audio_source: the source in effect; hm_audio_intent: the one asked for; hm_audio_ready: PAUDIO_BUILT and
 * PAUDIO_MEDIA bits (Windows always ready; Custom built, with media when a replacement is loaded).
 * hm_set_audio_player: a source of WAV clips, clip(ctx, e, &wav, &n, &own) gives event e (0..23) as a RIFF WAVE in
 * memory: 0, own the malloc'd block to free (or NULL: borrowed), or -1 (the game's own file plays).
 * hm_set_audio_stream: a source that plays as a stream of 16-bit mono PCM at rate (8000..192000): render fills
 * frames samples (fewer: silence after), event gets the game's sound ids (hm_audio_sound_id) and 0 when the stream
 * stops; the two are serialised by one lock.  media: its files are loaded (else it shows not ready).  One player a
 * source: either call replaces the other.  The stream runs on an AudioQueue of its own while its source is in
 * effect, pauses with hm_pause_begin and resumes where it was; quiet mode opens no device unless
 * hm_set_audio_stream_device(1) (tests).  hm_audio_streaming: the source whose device plays, -1 none;
 * hm_audio_stream_paused: 1 while the host pause holds it.  hm_audio_events: the sounds a source was given (tests).
 * hm_set_audio_hook: called with the source in effect after the player's choice. */
typedef int (*HmAudioClip)(void *ctx, int e, const uint8_t **wav, uint32_t *n, uint8_t **own);
typedef size_t (*HmAudioRender)(void *ctx, int16_t *pcm, size_t frames);
typedef void (*HmAudioEvent)(void *ctx, int id);
int hm_set_audio_source(int source);
int hm_audio_choose(int source);
int hm_audio_source(void);
int hm_audio_intent(void);
int hm_audio_ready(int source);
void hm_set_audio_player(int source, HmAudioClip clip, void *ctx, int media);
void hm_set_audio_stream(int source, HmAudioRender render, HmAudioEvent event, void *ctx, uint32_t rate, int media);
void hm_audio_sound_id(int id);
int hm_audio_streaming(void);
int hm_audio_stream_paused(void);
void hm_set_audio_stream_device(int on);
uint32_t hm_audio_events(int source);
void hm_set_audio_hook(void (*fn)(int source));

/* ---- extension PAU1: the host pause (nestable) ---- */
void hm_pause_begin(void);
void hm_pause_end(void);

/* ---- CUSTOM-03, MODERN-57 (host_win32.h HwCustomHooks; civ64's side: macos/mac_custom.h): the Custom style, its
 * list of graphics mods and the Modern mod kit, for the app menu and a later Options dialog.  The values are
 * host_win32.h's HW_MOD_* / HW_CUSTOM_*.  The entries are the list's (the Mac has no built-in Modern entry):
 *   count, name(i) (UTF-8, the entry's last path component), kind(i) (HM_MOD_* bits; 0 not known yet; HM_MOD_NOW when
 *   it could be shown in this run once used), selected() (-1 none), state() (HM_CUSTOM_* bits), reason() (why the
 *   selected entry cannot be used), modern_state() (unused on the Mac: 0), action(what, i, owner) (HM_CUSTOM_ADD
 *   gives the new entry's index or -1; the others 1 done / 0 not), cycle() (Switch Graphics: 1 when civ64 took the
 *   step, 0 for the profiles' own cycle; civ64 also passes it to hm_set_profile_cycle_hook).  hm_set_custom_hooks copies them (NULL: none); hm_custom_hooks gives the
 *   copy (every member NULL when none).  hm_player_profile: the player's switch to style p (PRESENT_PROFILE_*, the
 *   Modern style included; PRESENT_PROFILE_TOGGLE the cycle), as the Graphics items and the chord do. */
enum { HM_MOD_CIVWIN = 1, HM_MOD_CIVDOS = 2, HM_MOD_MODERN = 4, HM_MOD_NOW = 8, HM_MOD_BUILTIN = 16 };
enum { HM_CUSTOM_CHOSEN = 1, HM_CUSTOM_LIVE = 2, HM_CUSTOM_RESTART = 4, HM_CUSTOM_REFUSED = 8, HM_CUSTOM_MOD_WIN = 16,
       HM_CUSTOM_MOD_DOS = 32 };
enum { HM_CUSTOM_ADD, HM_CUSTOM_REMOVE, HM_CUSTOM_USE, HM_CUSTOM_CHOOSE, HM_CUSTOM_LEAVE, HM_CUSTOM_KIT,
       HM_CUSTOM_KIT_SCREEN };
typedef struct HmCustomHooks {
    int (*count)(void);
    const char *(*name)(int i);
    int (*kind)(int i);
    int (*selected)(void);
    int (*state)(void);
    const char *(*reason)(void);
    int (*modern_state)(void);
    int (*action)(int what, int i, void *owner);
    int (*cycle)(void);
} HmCustomHooks;
void hm_set_custom_hooks(const HmCustomHooks *h);
const HmCustomHooks *hm_custom_hooks(void);
void hm_player_profile(int p);

/* ---- FORUM-63 (state63; macos/mac_state.h, platform/win32/host_win32.h "Save States"): the host's part ----
 * Five slots (the app menu's "Save State" and "Load State"; Control+Command+1..5 or Control+F1..F5 saves,
 * Control+Option+Command+1..5 or Control+Shift+F1..F5 loads).  The host only routes; civ64 (macos/mac_state.m) does
 * the work through these hooks, all called on the main thread:  command(load, slot);  label(slot, out, max): the
 * slot's line for the menus (UTF-8), 1 used, 0 empty;  chooser(save, name): asked first by host_choose_file, 1
 * answered with the 8.3 name, 0 answered "cancelled", -1 not a Save State's;  poll(): at every host_poll_event.
 * The files STATE0..STATE5 with any extension (hm_state_slot) live in the state folder (hm_set_statedir). */
#define HM_STATE_SLOTS 5
typedef struct HmStateHooks {
    void (*command)(int load, int slot);
    int (*label)(int slot, char *out, int max);
    int (*chooser)(int save, char name[13]);
    void (*poll)(void);
} HmStateHooks;
void hm_set_state_hooks(const HmStateHooks *h);    /* NULL: none (the menus' items stay, grayed) */
int hm_set_statedir(const char *dir);              /* 0, or -1 (too long); "" or NULL: none */
int hm_state_slot(const char *rel);                /* STATEn.ext (any case): n 0..5, else -1 */
void hm_state_quiet(int on);                       /* 1: no sound, the game's waits not sat out (a restore) */
void hm_state_reveal(void);                        /* the window made hidden is shown now, in front */
void hm_state_leave(int code);                     /* ends the process at once: no settings written */
int hm_create_window_ex(int scale, int cw, int ch, int fullscreen, int visible);
enum { HM_IN_SETUP = 0, HM_IN_GAME = 1, HM_IN_HOST_BOX = 2 };
int hm_exit_state(void);                           /* HM_IN_*: a back end's box open, the game window open, else */
uint32_t hm_frames(void);                          /* the frames the game presented */
int hm_state_writing(void);                        /* 1 while the game has a Save State's file open */
const char *hm_executable_path(void);              /* this program's executable, NULL: unknown */
void hm_activate_process(long pid);                /* that process's application brought to the front */
void hm_state_wait(unsigned ms);                   /* AppKit's events for ms, the player's input dropped */

#endif /* CIV_HOST_MACOS_H */
