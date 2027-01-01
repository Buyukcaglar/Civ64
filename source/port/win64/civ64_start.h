/*
 * civ64_start.h - the start-up checks of civ64.exe (phase 6, P6-1/P6-2): the command line and the
 * data directory; extension SI: the single-instance start (at the end of this file).  Each check of
 * the command line and the data directory returns 0, or -1 with the cause as a sentence in `err`
 * (Windows-1252), which civ64_main.c shows in a message box before it exits with a non-zero code
 * (prompt 4 item 10).
 * Kept apart from civ64_main.c so that the Win32-headless test runs every check without a window
 * or a message box (tests/win32/test_host_win32.c).
 */
#ifndef CIV64_START_H
#define CIV64_START_H

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#define CIV64_PATH 260
/* CUSTOM-03: the Custom style (graphics=custom, --graphics custom), after PRESENT_PROFILE_MODERN (5): the list's
 * selected mod (graphics-mods.cfg) decides the profile the run starts in */
#define CIV64_GRAPHICS_CUSTOM 6

typedef struct Civ64Options {
    wchar_t data[CIV64_PATH];  /* --data DIR; empty: the lookup of civ64_locate.h */
    wchar_t dos_data[CIV64_PATH]; /* --dos-data DIR|ZIP|none; empty: the lookup */
    wchar_t amiga_data[CIV64_PATH]; /* --amiga-data extracted data directory|none */
    wchar_t atari_data[CIV64_PATH]; /* --atari-data extracted Atari ST directory|none */
    wchar_t music[CIV64_PATH];    /* extension AMS: --music-sfx DIR|ZIP|none; empty: the lookup */
    wchar_t graphics_mod[CIV64_PATH]; /* MOD-04: --graphics-mod DIR|ZIP, for its run (never saved); empty: the
                                       * remembered graphics_mod */
    wchar_t modern_pack[CIV64_PATH]; /* MODERN-03c: --modern-pack DIR|ZIP, for its run (never saved); empty: GameData's
                                      * Civ-Modern.zip, else its folder Civ-Modern */
    wchar_t mod_kit[CIV64_PATH]; /* MODERN-57: --mod-kit DIR: the mod kit's folder for its run (the probes; never saved) */
    wchar_t dump[CIV64_PATH];  /* --dump-frames DIR; empty: none */
    wchar_t dump_presented[CIV64_PATH]; /* --dump-presented DIR; empty: none */
    int scale;                 /* --scale auto|1..8: 0 = auto */
    int timing;                /* --timing host|classic: W16_TIMING_HOST or W16_TIMING_CLASSIC */
    /* extension S2: -1 when not given (civ64.cfg, else the default, decides) */
    int policy;                /* --scale-mode integer|fit: PRESENT_INTEGER, PRESENT_FIT */
    int filter;                /* --filter nearest|sharp|smooth|scalenx */
    int aspect;                /* --aspect square|4:3|gameplay|both (scale.h bits; extension A43) */
    int fullscreen;            /* --fullscreen: 1 */
    /* extension D3: -1 when not given (civ64.cfg's key graphics, else windows, decides) */
    int graphics;              /* --graphics windows|dos|...|modern|custom: PRESENT_PROFILE_* (modern: PRESENT_PROFILE_MODERN;
                                * CUSTOM-03 custom: CIV64_GRAPHICS_CUSTOM) */
    /* OPT-GFX-EGA-07: --graphics dos 0, dos-ega 1 (graphics PRESENT_PROFILE_DOS); -1 when neither was given */
    int dos_ega;
    /* extension M: --zoom default|-7..+7 (zoom_given 0: civ64.cfg's key map_zoom_step, map_zoom or zoom, else 0, decides) */
    int zoom;                  /* -7..7 */
    int zoom_given;
    /* extension WL: --windowless 0|1, -1 when not given (civ64.cfg's key windowless, else off, decides) */
    int windowless;
    /* extension CRT: --crt 0|1, -1 when not given (civ64.cfg's key crt_scanlines, else off, decides) */
    int crt;
    int window_w, window_h;    /* --window WxH (0: not given) */
    /* extension SI: --multi-instance, 1 when given (the automated tests' starts: civ64_single_instance) */
    int multi_instance;
    /* FORUM-63 (state63; civ64_state.h): --state-load 1..5 (internal: the restore of a Save State; 0: not given) and
     * --state-from PID (the civ64 that started the restore and waits for this one; 0: none) */
    int state_load;
    unsigned long state_from;
} Civ64Options;

/* argv[1..argc-1] (CommandLineToArgvW) into `o` */
int civ64_parse_args(int argc, wchar_t **argv, Civ64Options *o, char *err, size_t n);

/* Extension UX2: two of the start's choices, the command line's before civ64.cfg's (civ64_cfg.h).
 * civ64_start_aspect (extension UX3): o->aspect when --aspect was given (for that run only: never
 *   written), else the remembered key aspect_4_3 (civ64_cfg_aspect: 1 4:3, 0 square), else
 *   PRESENT_ASPECT_4_3, the default again since UX3 (decision X3; square from UX2 to UX3).  The keys
 *   aspect and aspect_320x200 of earlier builds are not read.  Extension A43: without --aspect, the bit
 *   PRESENT_ASPECT_PLAY is added when the key aspect_play_4_3 is "1" (civ64_cfg_aspect_play; off by default);
 *   --aspect gameplay gives that bit alone, --aspect both the two bits.
 * civ64_start_graphics: o->graphics when --graphics was given, else the remembered key graphics
 *   ("windows" or "dos"; anything else reads as absent), else PRESENT_PROFILE_WINDOWS.  The profile
 *   actually started can still fall back to Windows (hw_start_profile).  OPT-GFX-EGA-07: "dos-ega" reads as
 *   PRESENT_PROFILE_DOS too.
 * civ64_start_dos_ega (OPT-GFX-EGA-07): the run's DOS driver, 1 EGA, 0 VGA (OPT-GFX-PC98-03: 2 PC-98, the style
 * dos-pc98 or dos_graphics pc98): o->dos_ega when --graphics dos or
 *   dos-ega was given, else the key graphics ("dos-ega" 1, "dos" 0), else the key dos_graphics ("ega" 1; the
 *   DOS style the player chose last, kept while another style is remembered), else 0. */
struct Civ64Cfg;
int civ64_start_aspect(const Civ64Options *o, const struct Civ64Cfg *c);
int civ64_start_graphics(const Civ64Options *o, const struct Civ64Cfg *c);
int civ64_start_dos_ega(const Civ64Options *o, const struct Civ64Cfg *c);

/* The data directory `dir`: its absolute name into `full`, the back end's data directory set to
 * it, and its pinned civ.exe (size and SHA-256) read into a malloc'ed `*data`.  Refused: the
 * original game directory (\original\CIVWIN), a directory that does not exist or cannot be read,
 * a missing, unreadable or different civ.exe. */
int civ64_open_data(const wchar_t *dir, wchar_t full[CIV64_PATH], uint8_t **data, uint32_t *size,
                    char *err, size_t n);
/* The same for a ZIP source (the user's direction of 2026-10-29: read in memory, never extracted): the back end's
 * source set to the zip_size bytes zip (borrowed; the caller keeps them for the run), and the pinned civ.exe of
 * the ZIP's one civ.exe entry read into a malloc'ed `*data`; `from` (the ZIP's name) for the messages. */
int civ64_open_data_zip(const wchar_t *from, const uint8_t *zip, uint32_t zip_size, uint8_t **data, uint32_t *size,
                        char *err, size_t n);
/* The save folder (civ64_locate.h civ64_save_dir) for the back end: everything the game writes goes there. */
int civ64_open_saves(const wchar_t *dir, char *err, size_t n);

/* The --dump-frames directory: it must exist; the back end writes each present there. */
int civ64_open_dump(const wchar_t *dir, char *err, size_t n);

/* The VGA system font the emulated SYSTEM_FONT uses (host_system_font). */
int civ64_check_fonts(char *err, size_t n);

/* civ64's presentation defaults, before the core starts (extension D4b4): the Birth auto-continue on
 * (pdos_seq_set_autocontinue; the harness leaves it off unless --birth-continue 1); extension BS3: the
 * Birth synchronisation on (present_birth_sync, which opens the Windows Birth's store when the DOS
 * profile is registered; the harness leaves it off unless --birth-sync 1). */
void civ64_present_defaults(void);

/* ---- Extension SI (begin; the user's direction of 2026-10-16 about 19:44 UTC, "Host application shall
 * only be single instance"; the orchestrator's ruling on the original's own refusal, about 21:30 UTC):
 * one civ64 runs in the user's logon session.
 *
 * The first start owns a named mutex in Local\ (the logon session's namespace) for its whole run and
 * publishes its process id and creation time in a small named block beside it; once its civ.exe is loaded it
 * adds the game's own refusal text and caption to that block, read from the game's data (WinMain 1008:0070
 * shows them for a second instance: civ64_si_game_texts).  The operating system releases the mutex and the
 * block when the process ends, normally or not, so an ended civ64 never blocks the next start (an abandoned
 * mutex is taken over).  A later start opens no window of its own, reads no settings and ignores its command
 * line: it shows the game's own refusal box (that text and caption, the stop icon), as the original's second
 * instance does, and after its OK brings the running civ64 to the front (restored when minimized; its open
 * message box or dialog when it has one) and ends with code 0.  When the running civ64's program file is
 * another one (another folder: another user build), civ64's own box naming that folder takes the place of the
 * game's box (one box, never two).  A start with --multi-instance (the automated tests:
 * tests/win32/drive_civ64.py) neither takes nor looks at the lock.
 *
 * civ64_single_instance is the decision; its effects go through `ops`, so that the Win32-headless test
 * (tests/win32/test_single.c) drives every case with recorded effects.  Each step:
 *   1. acquire: 1 the lock is now this process's (the first start, or the running civ64 has ended
 *      meanwhile), -1 no lock can be made: the start goes on (CIV64_SI_RUN; a failure never blocks
 *      civ64), 0 another civ64 holds it;
 *   2. owner: the holder (Civ64SiHolder) with its program path (1), without it (2: it cannot be read), or
 *      0 (not published yet, or it has just ended);
 *   3. once per start, the box (tell): civ64's own box when same_program says the holder's program file is
 *      another one; else the game's refusal box as soon as the holder has published its texts.  After the
 *      box's OK the lock is tried again, so a civ64 closed meanwhile lets this start run;
 *   4. find: the holder's main frame (class Civ64Host) or, before it exists, another visible top-level
 *      window of that process (a start-up message box or file dialog); its visibility;
 * until the box was shown and a visible window was found, or wait_ms have passed in steps of step_ms
 * (CIV64_SI_WAIT_MS: the holder may be starting and have neither its texts nor a window yet; when the time
 * is up without the texts, no box is shown).  Then the window found, visible or not, is activated (none:
 * nothing) and the result is CIV64_SI_EXIT: the caller ends with code 0. */
#define CIV64_SI_RUN 0
#define CIV64_SI_EXIT 1
#define CIV64_SI_WAIT_MS 5000u
#define CIV64_SI_STEP_MS 100u
#define CIV64_SI_PATH 1024
#define CIV64_SI_TEXT 64                       /* the game's refusal text, with its terminating zero */
#define CIV64_SI_CAPTION 32                    /* and its caption */
#define CIV64_SI_SWITCH L"--multi-instance"

typedef struct Civ64SiHolder {
    unsigned long pid;
    wchar_t path[CIV64_SI_PATH];               /* its program file; empty when it cannot be read */
    wchar_t text[CIV64_SI_TEXT];               /* the game's refusal text and caption; empty until the */
    wchar_t caption[CIV64_SI_CAPTION];         /* holder has loaded its civ.exe */
} Civ64SiHolder;

typedef struct Civ64SiOps {
    void *ctx;
    unsigned wait_ms;
    unsigned step_ms;
    int (*acquire)(void *ctx);
    int (*owner)(void *ctx, Civ64SiHolder *h);
    int (*same_program)(void *ctx, const wchar_t *path);   /* 1: this program's file, 0: another */
    void *(*find)(void *ctx, unsigned long pid, int *visible);
    void (*activate)(void *ctx, void *window);
    void (*tell)(void *ctx, const wchar_t *text, const wchar_t *caption, unsigned type);   /* MB_* type */
    void (*sleep)(void *ctx, unsigned ms);
} Civ64SiOps;

/* the decision (exempt: --multi-instance was given): CIV64_SI_RUN or CIV64_SI_EXIT */
int civ64_single_instance(int exempt, const Civ64SiOps *ops);

/* civ64's own box's text for a holder whose program is `path` (another program file): it names the program's
 * folder */
void civ64_si_text(const wchar_t *path, wchar_t *out, size_t n);

/* The game's own refusal text and caption (WinMain 1008:0070..007E: MessageBox(NULL, DS:0056, DS:0076,
 * MB_ICONHAND)) from the loaded DGROUP image (ne_load done): 0, or -1 when either is not a string ending
 * within its bound. */
int civ64_si_game_texts(char text[CIV64_SI_TEXT], char caption[CIV64_SI_CAPTION]);

/* The Win32 operations: the lock `name` (NULL: civ64's own, CIV64_SI_NAME) in Local\, the boxes through
 * hw_message_box, waits of CIV64_SI_WAIT_MS / CIV64_SI_STEP_MS.  `state` is the operations' context
 * and must live as long as the process (the first start keeps its lock handles in it).
 * civ64_si_publish_texts: the first start (the lock's holder) adds the game's refusal text and caption to
 * its published block (Windows-1252, cut to their bounds); nothing when it does not hold the lock. */
typedef struct Civ64SiWin32 {
    wchar_t lock[128];
    wchar_t block[136];
    void *mutex;               /* the first start's lock, held to the end of the process */
    void *map;                 /* the first start's published block */
} Civ64SiWin32;
void civ64_si_win32(Civ64SiOps *ops, Civ64SiWin32 *state, const wchar_t *name);
void civ64_si_publish_texts(Civ64SiWin32 *state, const char *text, const char *caption);

/* Extension SI (end). */

#endif /* CIV64_START_H */
