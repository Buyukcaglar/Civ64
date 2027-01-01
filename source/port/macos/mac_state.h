/*
 * mac_state.h - FORUM-63 (state63) on macOS: Save States, five slots (win64/civ64_state.h, the Windows original;
 * docs/forum-63-record.md "state63", docs/ext-MAC131-record.md).  The same design: nothing in the recovered core
 * changes.
 *   Save State n = the game's own Save Game, started as the player starts it (the game's accelerator Ctrl+S, posted to
 *     the emulated queue), with the file chooser answered by the host: the game writes STATE0.SAV in the state folder
 *     (<the data directory>/States); when that file is complete and reads as a saved game it replaces STATEn.SAV.
 *   Load State n = a new civ64 process (the same program and command line, the settings as they are now, plus
 *     --state-load n --state-from <pid>) that runs the intro and the title unseen and unheard, chooses "Load a Saved
 *     Game" itself, answers the chooser with STATEn.SAV and shows its window when the game waits at the map; it then
 *     signals the civ64 that started it (SIGUSR1), which brings it to the front and ends.
 * The host's part (the menu, the shortcuts, the state folder's file names, the hooks) is platform/macos/host_macos.h
 * "Save States".
 */
#ifndef MAC_STATE_H
#define MAC_STATE_H

#include <stddef.h>
#include <stdint.h>

#define MAC_STATE_SLOTS 5
#define MAC_STATE_DIR "States"                 /* inside the data directory */

/* the command line's values a restore's new process must not get again, because the player changed them in the run
 * (the settings file holds the choice then): mac_state_argv's `drop` (civ64_state.h CIV64_STATE_DROP_*) */
enum { MAC_STATE_DROP_GRAPHICS = 1, MAC_STATE_DROP_ZOOM = 2, MAC_STATE_DROP_WINDOWLESS = 4, MAC_STATE_DROP_CRT = 8,
       MAC_STATE_DROP_ASPECT = 16 };

typedef struct MacStateEnv {
    const char *save_dir;                      /* the folder of the game's saves (the data directory) */
    int argc;                                  /* this process's command line (main's) */
    char **argv;
    void (*save_settings)(void);               /* the settings written as they are now */
    unsigned (*drop)(void);                    /* MAC_STATE_DROP_* now */
    void (*instance)(int hold);                /* the single-instance lock given up (0) or taken again (1) */
} MacStateEnv;

/* The slots' start: the state folder's place, the host's hooks.  The folder is made at the first save. */
void mac_state_start(const MacStateEnv *env);

/* The restore's start in the new process (--state-load slot; from: --state-from, the waiting civ64's process id or
 * 0).  `show` is called once when the game is there (0) or could not be restored (-1), before the window is shown. */
void mac_state_restore(int slot, long from, void (*show)(int failed));
int mac_state_restoring(void);                 /* 1 until the restore ended (either way) */
/* a line of the restore's timing in the file the environment variable CIV64_STATE_LOG names (else nothing) */
void mac_state_mark(const char *what);

/* ---- the pure parts (tests/test_mac_state.c) ---- */
int mac_state_file(int slot, char name[13]);   /* "STATEn.SAV" (0: the save in progress): 0, or -1 */
/* A saved game's line for the menus (UTF-8) from its file image: "Romans, Caesar, 3540 BC, saved 2026-11-16 21:05":
 * 1, or 0 when the file is not a saved game the core would read (out: empty). */
int mac_state_describe(const uint8_t *file, size_t n, int year, int month, int day, int hour, int minute, char *out,
                       size_t max);
/* The new process's arguments: argv[1..argc-1] without the options named in `drop`, without --fullscreen,
 * --scale-mode and --filter (the settings file has them), macOS's own (-psn_..., -NS... / -Apple... with their
 * values) and an earlier --state-load / --state-from, then "--state-load <slot> --state-from <pid>"; out[0] = exe,
 * out NULL-terminated, the numbers' text in num (two strings of 24).  The count, or -1 (more than max - 1). */
int mac_state_argv(int argc, char **argv, const char *exe, unsigned drop, int slot, long pid, char **out, int max,
                   char num[2][24]);
/* The save request's steps (pure; times in milliseconds) */
enum { MAC_STATE_IDLE = 0, MAC_STATE_ASKED, MAC_STATE_SENT, MAC_STATE_WRITING, MAC_STATE_LATE };
#define MAC_STATE_SENT_MS 6000u
#define MAC_STATE_WRITE_MS 5000u
#define MAC_STATE_LATE_MS 60000u
typedef struct MacStateSave {
    int stage;
    int slot;
    uint64_t at;
} MacStateSave;
int mac_state_save_ask(MacStateSave *s, int slot, uint64_t now);       /* 1 taken, 0 refused */
int mac_state_save_chooser(MacStateSave *s, uint64_t now);             /* 1 this request's, 0 a late one's, -1 none */
int mac_state_save_tick(MacStateSave *s, uint64_t now);                /* 0, 1 no chooser in time, 2 no file */

#endif /* MAC_STATE_H */
