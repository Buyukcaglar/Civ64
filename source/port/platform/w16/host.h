/*
 * host.h - services that the back ends (platform/win32, tests/headless) provide to the portable
 * layers (core, rt, platform/w16).  The portable layers include only <stdint.h>, <stddef.h>,
 * <string.h> and <limits.h>; everything that touches the host goes through these functions.
 *
 * Both back ends implement every function.  Strings are byte strings (Windows-1252 game text,
 * UTF-8 host paths are the back end's business).
 */
#ifndef CIV_HOST_H
#define CIV_HOST_H

#include <stddef.h>
#include <stdint.h>

/* ---- memory -------------------------------------------------------------------------------- */
void *host_alloc(size_t n);          /* zero-filled; never returns NULL (fatal on failure) */
void host_free(void *p);

/* ---- diagnostics ----------------------------------------------------------------------------- */
/* A port-level or emulated fault.  Does not return. */
void host_fault(int kind, uint32_t address, uint32_t site, const char *what);
void host_log(const char *msg);      /* harness log / debugger output; may do nothing */
/* Checked build: one function (SSSS:OOOO and name) whose frame was entered; vm_shutdown reports
 * each entered function once per report (function coverage).  Back ends may ignore it. */
void host_coverage(uint32_t addr, const char *name);
/* The emulated program terminated (INT 21h 4Ch, the run-time's exit path).  Does not return. */
void host_exit(int code);

/* ---- files of the run's data directory (the virtual DOS drive, DESIGN 4) --------------------- */
/* Paths are relative to the data directory, with '\' separators, already validated as 8.3
 * names by rt.  Return a host file id >= 0, or -1. */
enum HostOpenMode { HOST_OPEN_READ = 0, HOST_OPEN_WRITE = 1, HOST_OPEN_RW = 2 };
int host_file_open(const char *relpath, int mode, int create, int truncate);
int32_t host_file_read(int fid, void *buf, uint32_t n);    /* bytes read, -1 on error */
int32_t host_file_write(int fid, const void *buf, uint32_t n);
int32_t host_file_seek(int fid, int32_t off, int whence); /* new position or -1 */
int32_t host_file_size(int fid);
int host_file_close(int fid);
int host_file_truncate(int fid);                          /* size = current position; 0 or -1 */
int host_file_exists(const char *relpath);
int host_file_delete(const char *relpath);
/* enumerate directory entries matching a DOS wildcard; returns count written (<= max) */
int host_dir_list(const char *reldir, const char *pattern, char (*names)[13], int max);

/* ---- time ------------------------------------------------------------------------------------ */
/* local date and time for the virtual DOS (INT 21h 2Ah/2Ch); the headless back end returns a
 * fixed, harness-set value */
typedef struct HostDateTime {
    uint16_t year;
    uint8_t month, day, dow;          /* dow: 0 = Sunday */
    uint8_t hour, minute, second, hundredths;
} HostDateTime;
void host_local_datetime(HostDateTime *t);
uint64_t host_now_us(void);          /* monotonic host clock */
void host_sleep_until_us(uint64_t t);/* classic timing: wait for real time to catch up */

/* ---- MODERN-18 (docs/modern-performance.md): one worker thread for the presentation's decoding ---------------------
 * host_worker_start runs fn(arg) on a thread of its own, below normal priority, and returns 0; or -1 when the back end
 * has none (headless: the presentation decodes on the core's thread, as always) and fn never runs.  One worker at a
 * time: host_worker_join waits until fn has returned (at once when none runs).  host_worker_lock/unlock: one lock (not
 * recursive) the worker and the core's thread share.  host_worker_nap: the calling thread sleeps about a millisecond.
 * The worker calls nothing of w16 or the host but these and host_alloc/host_free. */
int host_worker_start(void (*fn)(void *arg), void *arg);
void host_worker_join(void);
void host_worker_lock(void);
void host_worker_unlock(void);
void host_worker_nap(void);
/* MODERN-27 (item 5): host_worker_urge(1), by a thread that waits for the job the worker does now: the worker at
 * normal priority (below normal, any other process's load kept it from its job while the presentation waited:
 * 27 s once); host_worker_urge(0), by the worker between its jobs: below normal again.  Nothing without a worker */
void host_worker_urge(int on);

/* ---- MODERN-24 (docs/modern-performance.md): the presentation's compose on several threads ---------------------------
 * host_par_threads: the threads host_par_run uses, the caller's included (1: the caller alone; Win32: the processors
 * in the process's affinity mask (MODERN-44; a run wakes at most that many - 1 workers), at most 32, or CIV64_THREADS;
 * headless and macOS: 1).  host_par_run calls fn(arg, i) once for each i in
 * 0 .. n - 1, on the pool's threads and the caller's, in any order, and returns when every call has returned (with one
 * thread: in order, on the caller's).  host_par_lock / host_par_unlock: HOST_PAR_LOCKS locks (k modulo the count, not
 * recursive) the calls share.  The calls run nothing of w16 or the host but these and host_alloc / host_free. */
#define HOST_PAR_LOCKS 64
int host_par_threads(void);
void host_par_run(int n, void (*fn)(void *arg, int i), void *arg);
void host_par_lock(int k);
void host_par_unlock(int k);
/* MODERN-26: host_par_start: host_par_run's calls on the pool's threads alone, returning at once (0) while they run, so
 * that the caller's thread goes on (the core's ticks while the pool composes); -1 when there is no pool to take them
 * (one thread; headless and macOS always): nothing was run, the caller runs host_par_run instead.  host_par_busy: 1
 * while calls of the last start have not all returned; host_par_wait: until they have (what they wrote is then the
 * caller's to read).  A host_par_run or host_par_start waits for the last start's calls first */
int host_par_start(int n, void (*fn)(void *arg, int i), void *arg);
int host_par_busy(void);
void host_par_wait(void);
/* MODERN-27 (item 5): the last start's calls not yet taken by a thread never run: the count of those taken (calls
 * 0 .. count - 1, which return as usual: host_par_wait), -1 when no start's calls may still run */
int host_par_stop(void);

/* ---- presentation and input (implemented later in phase 4/5; headless records) ---------------- */
/* The core frame: the virtual screen (w x h palette indices, rows w bytes apart: 640x480 until
 * the game screen, FIDELITY F105) and its palette at every present of w16 (w16_present calls it
 * after present_core_frame, whatever the graphics profile).
 * The headless back end hashes it (the core frame hash of the base trace); both back ends write it
 * for --dump-frames.  It no longer shows anything (extension S1: host_show shows). */
void host_present(const uint8_t *screen, int w, int h, const uint8_t *rgb256x3,
                  int x0, int y0, int x1, int y1);
/* The game screen (FIDELITY F105, DESIGN.md 12.4): w16 asks once per run, when the game opens its
 * map window, for the virtual screen's size during the game.  1 with *w x *h (w16 clamps it to
 * 640..2726 x 480..1600), or 0 to keep 640x480.  Win32: the client's size at the current scale
 * (present_game_screen); headless: `--game-screen`. */
int host_game_screen(int32_t *w, int32_t *h);
/* FIDELITY F110: while the game runs, the game screen's size for the current view at the scale of
 * the game's start (Win32: present_game_screen_follow; headless: as host_game_screen), asked at the
 * game's PeekMessage calls.  1 with *w x *h, 0 to keep the screen. */
int host_game_screen_follow(int32_t *w, int32_t *h);
/* The presented picture (extension prompt 5.1, 5.7; present/): present/ drew the client rectangle
 * [x0, x1) x [y0, y1) into the picture buffer the back end gave to present_set_view; the back end
 * shows that rectangle 1:1 (Win32: to the window; an empty rectangle shows nothing).  `logical` is
 * the presented logical frame, w x h XRGB pixels, which the headless back end hashes (the presented
 * frame hash, DESIGN.md 12).  Called at every present of present/. */
void host_show(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint32_t *logical,
               int32_t w, int32_t h);
/* host input event for the emulated system queue */
typedef struct HostEvent {
    uint16_t type;        /* HOST_EV_* */
    uint16_t vk;          /* virtual key */
    uint16_t scan;        /* scan code | 0x100 extended */
    uint16_t ch;          /* Windows-1252 character: for HOST_EV_KEYDOWN the key's translation,
                             0x8000 | char (0 none), posted by TranslateMessage when the game
                             translates that key down (w16_queue_post_key, FIDELITY F32); for
                             HOST_EV_CHAR a character message without a key down */
    int16_t x, y;         /* virtual-screen coordinates (see frame) */
    uint16_t buttons;     /* MK_ flags */
    uint8_t frame;        /* the presentation frame x and y belong to, stamped at arrival (extension
                             D3, K5; present/input.h PI_FRAME_*): 0 the virtual screen; the filter
                             stage converts the others before posting (draft A 10.1) */
} HostEvent;
enum { HOST_EV_NONE = 0, HOST_EV_KEYDOWN, HOST_EV_KEYUP, HOST_EV_CHAR, HOST_EV_MOUSEMOVE,
       HOST_EV_LBUTTONDOWN, HOST_EV_LBUTTONUP, HOST_EV_RBUTTONDOWN, HOST_EV_RBUTTONUP,
       HOST_EV_QUIT };
int host_poll_event(HostEvent *ev);  /* 1 if an event was returned (stamped by the arrival stage) */

/* The game's cursor (SetCursor, user_cursor.c, through present/'s cursor route present_cursor):
 * `res` is a module cursor's RT_CURSOR resource (hotspot words, then the DIB with its XOR and AND
 * masks; `len` bytes), or NULL with `idc` a predefined IDC_* number, or NULL with 0 for no cursor.
 * Read-only.  It replaces a pointer of host_set_cursor_pixels. */
void host_set_cursor(const uint8_t *res, uint32_t len, uint16_t idc);
/* The presentation's own pointer (extension 5.4, D-3; DESIGN.md 12.5, K5): w x h pixels 0xAARRGGBB,
 * top-down, alpha 0 (transparent) or 255 (opaque), in logical pixels of the presented frame, hot spot
 * (hot_x, hot_y); NULL hides the cursor.  The back end scales it as it scales the game's cursor
 * (DESIGN.md 12.2: nearest neighbour by its cursor factors, the hot spot multiplied the same way) and
 * makes it again when the factors change.  w and h at most 256.  Never changes emulated state. */
void host_set_cursor_pixels(const uint32_t *argb, int32_t w, int32_t h, int32_t hot_x, int32_t hot_y);

/* ---- sound ----------------------------------------------------------------------------------- */
void host_play_sound(const char *relpath, int async);   /* NULL path: stop */
void host_beep(void);                                   /* MessageBeep: the default sound */

/* ---- fonts --------------------------------------------------------------------------------- */
/* The host's VGA system font file (vgasys.fon in the Windows fonts directory), read once, for
 * SYSTEM_FONT (prompt 5.5 "Text and fonts"); NULL with *size 0 when it cannot be read.  The back
 * end owns the bytes.  Fonts are never installed. */
const uint8_t *host_system_font(uint32_t *size);

/* ---- the DOS version's files (extension 5.1, 5.9; DESIGN.md 12.x) ---------------------------- */
/* Read-only access to the files of Civilization for DOS that phase R located (civ64_locate.h): a
 * folder, or the folder of CIV.EXE inside a ZIP held in memory.  `name` is a plain 8.3 name (ASCII
 * letters, digits, '_', '-' and at most one '.', no path separator), compared ignoring ASCII case
 * with the names of that folder's top level only.  The whole file is read into buf, which the
 * caller sized to `size`, the pinned size; a file of any other size is not read.  Nothing in the DOS
 * source is ever created, written, renamed or changed.  Only present/dos calls this, once per file,
 * before the emulation starts.  Results: HOST_DOS_NONE no DOS source; HOST_DOS_MISSING no such file
 * (a directory of that name, or an invalid name, counts as missing); HOST_DOS_SIZE its size differs;
 * HOST_DOS_ERROR unreadable, or a ZIP entry that fails its CRC-32. */
enum { HOST_DOS_OK = 0, HOST_DOS_NONE, HOST_DOS_MISSING, HOST_DOS_SIZE, HOST_DOS_ERROR };
int host_dos_read(const char *name, uint8_t *buf, uint32_t size);
/* The DOS source for messages: its folder or ZIP as a Windows-1252 host path; "" without one. */
const char *host_dos_where(void);

/* ---- the Windows data directory's files for the presentation (extension BS1; DESIGN.md 12.10) -- */
/* Read-only access, the twin of host_dos_read, to the files of the run's data directory (the
 * directory of the virtual DOS drive, DESIGN 4: civ64's Windows data folder, the harness's run
 * directory).  `name` is a plain 8.3 name (ASCII letters, digits, '_', '-' and at most one '.', no
 * path separator), compared ignoring ASCII case with the names of that directory's top level only.
 * A file of at most `cap` bytes is read whole into buf: HOST_DATA_OK with *size its size.  A larger
 * file is not read: HOST_DATA_SIZE with *size its size (cap 0 with buf NULL asks for the size).
 * HOST_DATA_MISSING: no data directory, no such file (a directory of that name, or an invalid name,
 * counts as missing); HOST_DATA_ERROR: unreadable.  Nothing is created, written, renamed or changed,
 * and no file id of host_file_open is used or moved.  Only present/bs calls this, once per file,
 * before the emulation starts, and (extension SL) the DOS slot screen (present/dos/pdos_scn_slots.c),
 * for the .SAV files it lists while the core waits in its file chooser; no core, rt or platform/w16
 * path calls it (the base trace and G-1 cannot see it). */
enum { HOST_DATA_OK = 0, HOST_DATA_MISSING, HOST_DATA_SIZE, HOST_DATA_ERROR };
int host_data_read(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size);
/* ---- extension SL (begin): the data directory's saved games for the DOS slot screen ------------- */
/* The files of host_data_read's directory (its top level, files only) whose plain 8.3 name (as
 * host_data_read takes it; Win32: the long name, as hw_find_name compares long names, so a file
 * whose long name is not a plain 8.3 name is not listed) ends in "." + ext, ASCII case ignored:at most max into out, in no particular order, each with its
 * last write time (Win32: the file system's, 100 ns units; headless: hh_data_set_time's for that
 * name, else the order of the run's own opens for writing, 1 for the first, else 0).  Returns the
 * count written; 0 without a data directory.  Read only, like host_data_read; only
 * present/dos/pdos_scn_slots.c calls it, while the core waits in its file chooser. */
typedef struct HostDataFile {
    char name[13];
    uint64_t mtime;
} HostDataFile;
int host_data_list(const char *ext, HostDataFile *out, int max);
/* ---- extension SL (end) ------------------------------------------------------------------------ */

/* ---- port-level message box (missing civ.exe, font failure, ...) ------------------------------ */
/* The caption of every port-level error and message box, and the host window's title bar text
 * (extension LP, the user's requests of 2026-10-11: "Sid Meier's Civilization 64bit", the captions
 * with "yes update Error and message-box captions also"); HOST_CAPTIONW is the wide form for the
 * Win32 code.  The game's own dialogs (inside the emulation) are not affected. */
#define HOST_CAPTION "Sid Meier's Civilization 64bit"
#define HOST_WIDE2_(s) L##s
#define HOST_WIDE_(s) HOST_WIDE2_(s)
#define HOST_CAPTIONW HOST_WIDE_(HOST_CAPTION)
void host_message(const char *title, const char *text);

/* ---- the common file dialogs (COMMDLG, platform/w16/commdlg.c) ------------------------------ */
/* The user's choice of a file in the data directory, the only directory of the virtual drive:
 * save 0 = Open, 1 = Save As; title and defext as the game passes them ("" when absent).  On a
 * choice, name receives a DOS name (at most 8.3, any case; w16 validates it and adds defext) and
 * the result is 1; 0 = cancelled.  The headless back end answers from the harness's queue.
 * Extension SL: with the DOS graphics visible at the core's Load a Saved Game or Save Game chooser,
 * both back ends show the DOS slot screen instead (present/slots.h; headless: only with the harness's
 * --slot-input queue not empty); a switch to the Windows graphics there opens the host's chooser in
 * the same call. */
int host_choose_file(int save, const char *title, const char *defext, char name[13]);
/* Save As with OFN_OVERWRITEPROMPT on an existing file: 1 = replace it, 0 = choose again (extension SL:
 * 1 without a question for the name the DOS slot screen just returned; DOS asks none, O11:036A) */
int host_confirm_overwrite(const char *name);

/* ---- extension TLD: a service of w16 for the back ends (gdi_pal.c) ------------------------------- */
/* The output the game drew since the last present, shown to the presentation now (the Windows frame,
 * every profile and the picture shown), without a present of the core frame trace.  w16 calls it before
 * host_choose_file (commdlg.c); a back end calls it before its own modal box or loop blocks the game
 * thread over the game's picture, so that the box stands over the game's current picture, as under
 * Windows 3.1, not over the last present.  Not from inside the observer's guard. */
void w16_present_view(void);

/* ---- OPT-DISPLAY-NATIVE-MENU (docs/native-menu-record.md): w16's services for an OS native game menu ----------- */
/* w16_native_menu_want(on): the back end asks that the native menu show the game's menu bars (1) or w16 again (0).
 * w16 applies it at the game's next PeekMessage without a range, outside its own menu, scroll, move and size loops
 * and while no window holds the capture: each shown top-level window with a menu loses (or gets back) its bar, as
 * SetMenu changes the frame in Windows 3.1 (the client grows or shrinks, WM_SIZE, WM_MOVE). The menus, their
 * handles (GetMenu) and every change the game makes to them stay.
 * w16_native_menu: the owner while applied, the first shown top-level window with a menu (0: none or not applied),
 * with its menu; *gen: the menus' generation, which changes at every change of an item and every menu made or
 * destroyed (the owner is asked again each time).
 * w16_native_menu_item: the item at pos of a menu: its MF_* flags, its command or its popup's handle, its text
 * (Windows-1252, NUL-terminated, at most max - 1 bytes; '&' and the tab as the game wrote them): 1, or 0 none.
 * w16_native_menu_track_fn (set by the back end): the back end's menu loop, run where w16's would run (inside
 * DefWindowProc's WM_SYSCOMMAND SC_KEYMENU or SC_MOUSEMENU of the owner, after the game's accelerators, while w16
 * has sent WM_INITMENU and holds the capture for the owner): by_mouse 0 from the keyboard (ch 0: Alt or F10;
 * else the character typed with Alt), 1 after w16_native_menu_click. It returns the command chosen, 0 none; w16
 * then releases the capture, sends WM_MENUSELECT(0, 0xFFFF) and posts WM_COMMAND(command, 0) as its own menu does,
 * when the item is still in the owner's menu and neither grayed nor disabled.
 * w16_native_menu_idle: called by the back end while its loop runs (each few milliseconds): the emulated messages
 * that are due are dispatched (timers, paints, posted messages; at most 64), as w16's own menu loop dispatches
 * them. Input is the loop's, as w16's loop takes the input queued before it: each key press and release queued
 * goes to w16_native_menu_key_fn (set by the back end; the message, its virtual key and lParam, in order), the
 * characters and the mouse input are dropped (the loop makes its characters from the keys). 1 while the loop may
 * go on, 0 when it must end: the owner was destroyed, the capture was taken from it, or WM_QUIT (posted again).
 * w16_native_menu_click: a click on the native bar, posted to the owner as WM_SYSCOMMAND(SC_MOUSEMENU | HTMENU, 0)
 * (Windows 3.1's DefWindowProc turns the click on the bar into it): 1, or 0 without an owner, while the owner is
 * disabled (a modal dialog: a disabled window takes no click) or while a w16 system loop runs. */
void w16_native_menu_want(int on);
uint16_t w16_native_menu(uint16_t *hmenu, uint32_t *gen);
/* OPT-DISPLAY-SYS75 (docs/system75-record.md): w16_skin_want(on): the back end asks for the Simulated Apple System
 * 7.5 skin (1) or Windows 3.1's chrome (0). Applied as w16_native_menu_want: at the game's next PeekMessage without
 * a range, outside w16's loops and while no window holds the capture, then the desktop, every frame and the
 * built-in controls are drawn again. Only pixels change: the metrics, the frames' parts, every hit test and what
 * the game reads stay Windows 3.1's; the chrome's text is Chicago (w16_chicago.c). */
void w16_skin_want(int on);
int w16_native_menu_item(uint16_t hmenu, int pos, uint16_t *flags, uint16_t *id, char *text, int max);
int w16_native_menu_click(void);
int w16_native_menu_idle(void);
extern uint16_t (*w16_native_menu_track_fn)(int by_mouse, int ch);
extern void (*w16_native_menu_key_fn)(uint16_t message, uint16_t vk, uint32_t lParam);

/* ---- OPT-DISPLAY-NATIVE-WINDOWS-08 (docs/native-windows-record.md 14): the CIVILIZATION window as the host's -------
 * w16_native_map_want(on): the back end shows the CIVILIZATION window (class "CIV") as its own window, with native
 * chrome and scroll bars (1), or no longer (0). Applied as w16_native_menu_want, after it: the first shown top-level
 * "CIV" window that is not minimized is placed so that its client is the whole screen, its frame, caption and scroll
 * bars outside it (WM_SIZE, WM_MOVE); its rectangle before, the normal one of a maximized window, is kept, written to
 * the layout (F103) instead of the fill and given back at 0 (an edge on the screen's edge follows the screen, F105).
 * While applied the fill follows each new screen size and each change of the frame (a scroll bar hidden or shown).
 * w16_native_map: the filled window, 0 none.
 * w16_native_scroll: the native scroll bar's input, posted to the filled window as its own scroll bar sends it
 * (user_scrolltrack.c): WM_VSCROLL (vert 1) or WM_HSCROLL (0) with the SB_* code and the position: 1, or 0 without
 * a filled window, without that bar, while it is disabled (a modal dialog) or while a w16 system loop runs.
 * w16_native_scroll_info: that bar's range and position and the client's extent along it (the page the native thumb
 * shows): 1, or 0 without the filled window or the bar. */
void w16_native_map_want(int on);
uint16_t w16_native_map(void);
/* MODERN-26: w16_layout_pending(fw, fh): 1 while the game's screen does not follow the host yet: the frame last
 * presented (fw x fh) is not the screen's size, the screen is not the size host_game_screen_follow asks, the map
 * window is wanted and does not fill the screen, a shown window's WM_PAINT is pending, or (MODERN-35) the native
 * menu's want is not applied yet; 0 before the game began and
 * while a system loop or the capture keeps them from following. host_layout_pending(fw, fh): the back end's answer (Win32: the native windows' admission and
 * map want as its next show would set them, then w16_layout_pending; MODERN-35: or the stage's native scroll bars or
 * menu bar not yet as the pump's next step gives them; headless and macOS: 0). present/ keeps the
 * window's picture meanwhile (the layout hold, host clock only). */
int w16_layout_pending(int32_t fw, int32_t fh);
int host_layout_pending(int32_t fw, int32_t fh);
int w16_native_scroll(int vert, uint16_t code, int16_t pos);
int w16_native_scroll_info(int vert, int16_t *min, int16_t *max, int16_t *pos, int16_t *page);

/* NW-09d (docs/native-windows-record.md 15): frameless windows while the CIVILIZATION window is the host's.
 * w16_native_frameless_fn (set by the back end, NULL: none): 1 when the back end draws top-level window hwnd's frame and
 * caption itself (an OS window of its own); asked at the game's PeekMessage. Such a window draws only its body (the
 * window less its frame and caption), hides only that of the windows below, and a mouse point in its frame or caption
 * goes to the window below. w16_native_frameless: whether hwnd is frameless now.
 * w16_native_part_token: the back end's next n mouse messages at (x, y) (within 2 pixels) to frameless window hwnd's
 * frame reach it (its native caption or close button given as the Win16 part's point). */
extern int (*w16_native_frameless_fn)(uint16_t hwnd);
int w16_native_frameless(uint16_t hwnd);
void w16_native_part_token(uint16_t hwnd, int16_t x, int16_t y, int n);

/* NW-09e (docs/native-windows-record.md 15): the move/size loop of a frameless window (user_syscmd.c) draws no outline
 * on the screen (its Win16 rectangle is not what the player sees); w16_native_track_fn (set by the back end, NULL:
 * none) is told instead: on 1 with the window's rectangle at the loop's start (r0, screen l, t, r, b) and the outline's
 * now (cur) at the start and at every change, on 0 once when the loop ends (before the window is moved). */
extern void (*w16_native_track_fn)(uint16_t hwnd, int on, const int16_t r0[4], const int16_t cur[4]);

#endif /* CIV_HOST_H */
