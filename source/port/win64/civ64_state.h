/*
 * civ64_state.h - FORUM-63 (state63): Save States, five slots (the user's decision of 2026-11-16: "do not implement
 * it as game core feature, rather implement it platform specific Save State, which can be saved and restored quickly",
 * "Save States with 5 slots, not a single slot").  docs/forum-63-record.md, section "state63".  The code is
 * civ64_state.inc, compiled as a part of civ64_start.c (no build list changes; the Win32-headless tests link it).
 *
 * The design (the record has the feasibility study): nothing in the recovered core changes.
 *   Save State n = the game's own Save Game, started as the player starts it (the game's accelerator Ctrl+S, posted to
 *     the emulated queue), with the file chooser answered by the host: the game writes STATE0.SAV in the state folder
 *     (Save\States); when that file is complete and reads as a saved game it replaces STATEn.SAV (a failed save leaves
 *     the slot as it was).  Only where the game takes Save Game: in play, at the map, no dialog open.
 *   Load State n = a new civ64 process (the same program, the same command line and settings as they are now, plus
 *     --state-load n) that runs the intro and the title unseen and unheard, chooses "Load a Saved Game" itself, answers
 *     the chooser with STATEn.SAV and shows its window when the game waits at the map; the civ64 that started it keeps
 *     its window until then and ends.  From play and from the title menu.
 * The host's part (the menu, the shortcuts, the state folder's file names, the hooks) is platform/win32/host_win32.h
 * "Save States".
 */
#ifndef CIV64_STATE_H
#define CIV64_STATE_H

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#define CIV64_STATE_SLOTS 5
#define CIV64_STATE_DIR L"States"              /* inside the save folder */

/* the command line's values a restore's new process must not get again, because the player changed them in the run
 * (the settings file holds the choice then): civ64_state_cmdline's `drop` */
enum { CIV64_STATE_DROP_GRAPHICS = 1, CIV64_STATE_DROP_ZOOM = 2, CIV64_STATE_DROP_WINDOWLESS = 4,
       CIV64_STATE_DROP_CRT = 8, CIV64_STATE_DROP_ASPECT = 16 };

typedef struct Civ64StateEnv {
    const wchar_t *save_dir;                   /* the save folder (civ64_save_dir) */
    void (*save_settings)(void);               /* the settings written as they are now */
    unsigned (*drop)(void);                    /* CIV64_STATE_DROP_* now */
    void (*instance)(int hold);                /* the single-instance lock given up (0) or taken again (1) */
} Civ64StateEnv;

/* The slots' start: the state folder's place, the host's hooks.  The folder is made at the first save. */
void civ64_state_start(const Civ64StateEnv *env);

/* The restore's start in the new process (--state-load slot; from: --state-from, the waiting civ64's process id or
 * 0): from now the Save States step drives the game to the saved game.  `show` is called once when the game is
 * there (0) or could not be restored (-1), before the window is shown: civ64 switches to the run's graphics style. */
void civ64_state_restore(int slot, unsigned long from, void (*show)(int failed));
int civ64_state_restoring(void);               /* 1 until the restore ended (either way) */
/* a line of the restore's timing in the file the environment variable CIV64_STATE_LOG names (probes; else nothing) */
void civ64_state_mark(const char *what);

/* ---- the pure parts (tests/win32/test_locate.c) ---- */
/* slot 0..5's file name ("STATEn.SAV"; 0 the save in progress): 0, or -1 */
int civ64_state_file(int slot, char name[13]);
/* A saved game's line for the menus from its file image (n bytes) and its time: "Romans, Caesar, 3540 BC, saved
 * 2026-11-16 21:05" (the civilization's plural and the leader as the file has them, Windows-1252): 1, or 0 when the
 * file is not a saved game the core would read (out: empty). */
int civ64_state_describe(const uint8_t *file, size_t n, int year, int month, int day, int hour, int minute,
                         wchar_t *out, size_t max);
/* The new process's command line: argv[0..argc-1] (this process's, argv[0] replaced by `exe` when not NULL), without
 * the options named in `drop`, without --fullscreen, --scale-mode and --filter (the settings file has them), without
 * an earlier --state-load / --state-from, then "--state-load <slot> --state-from <pid>"; every argument quoted as
 * CommandLineToArgvW reads it.  0, or -1 (too long for n). */
int civ64_state_cmdline(int argc, wchar_t **argv, const wchar_t *exe, unsigned drop, int slot, unsigned long pid,
                        wchar_t *out, size_t n);
/* The save request's steps (pure; times in milliseconds): tests */
enum { CIV64_STATE_IDLE = 0, CIV64_STATE_ASKED, CIV64_STATE_SENT, CIV64_STATE_WRITING, CIV64_STATE_LATE };
#define CIV64_STATE_SENT_MS 6000u              /* the game must open its Save Game chooser within this */
#define CIV64_STATE_WRITE_MS 5000u             /* and have written the file within this */
#define CIV64_STATE_LATE_MS 60000u             /* a chooser this late after a refused request is still cancelled */
typedef struct Civ64StateSave {
    int stage;                                 /* CIV64_STATE_* */
    int slot;
    uint64_t at;                               /* when the stage began */
} Civ64StateSave;
/* the player's command: 1 taken, 0 refused (another request is on its way) */
int civ64_state_save_ask(Civ64StateSave *s, int slot, uint64_t now);
/* the game's Save Game chooser: 1 this request's (the file is STATE0.SAV; stage WRITING), 0 a late one's (cancel it),
 * -1 the player's own (not a request's) */
int civ64_state_save_chooser(Civ64StateSave *s, uint64_t now);
/* the time passing: 0 nothing, 1 the SENT request got no chooser in time (say so; stage LATE), 2 the WRITING one no
 * complete file in time (say so; stage IDLE) */
int civ64_state_save_tick(Civ64StateSave *s, uint64_t now);

#endif /* CIV64_STATE_H */
