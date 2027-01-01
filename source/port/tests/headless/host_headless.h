/* host_headless.h - test-side controls of the headless back end. */
#ifndef CIV_HOST_HEADLESS_H
#define CIV_HOST_HEADLESS_H

#include <setjmp.h>
#include <stdint.h>

#include "../../platform/w16/host.h"

void hh_set_datadir(const char *dir);
/* the next answer of the common file dialogs (an 8.3 name, "" = cancel); -1 when full */
int hh_push_file_answer(const char *name);
void hh_push_event(const HostEvent *ev);
int hh_read_file(const char *path, uint8_t **data, uint32_t *size);

/* The DOS source of host_dos_read (extension D2; ext-d1-draft-E.md E.3.2): a folder, or a file
 * ending in .zip (read whole; the folder of its one civ.exe, or of civ_unp.exe, is the source); NULL
 * or "": none.  0, or -1 (then no source).  hh_set_dos_zip: a ZIP held in memory by the caller
 * (borrowed until the next call); `where` is what host_dos_where reports. */
int hh_set_dos_source(const char *path);
int hh_set_dos_zip(const uint8_t *data, uint32_t size, const char *where);
/* Tests: from now on host_dos_read of `name` (ASCII case ignored) reports HOST_DOS_MISSING, _SIZE
 * or _ERROR, or (HH_DOS_FLIP) flips one bit of a successful read, which the SHA-256 check then
 * catches; kind 0 removes it; a NULL name removes all. */
enum { HH_DOS_MISSING = 1, HH_DOS_SIZE, HH_DOS_ERROR, HH_DOS_FLIP };
void hh_dos_inject(const char *name, int kind);
/* extension BS1: the same for host_data_read (the run's data directory): HH_DOS_MISSING or
 * HH_DOS_ERROR reports HOST_DATA_MISSING or _ERROR, HH_DOS_FLIP flips one bit of a successful read
 * (HH_DOS_SIZE is ignored: the size is the file's); kind 0 removes it; a NULL name removes all. */
void hh_data_inject(const char *name, int kind);

/* ---- extension SL (begin) ---- */
/* host_data_list's time of `name` (ASCII case ignored; at most 16 names; t 0 removes it; a NULL name removes
 * all): without one a file's time is the order of the run's opens of it for writing (1 for the first), else 0 */
void hh_data_set_time(const char *name, uint64_t t);
/* The DOS slot screen's input (`--slot-input`): tokens separated by commas, queued in order across the run's
 * slot screens: up, down, return, space, escape, alth, altv, char:C (one printable character), press:X:Y,
 * release:X:Y, move:X:Y, rpress:X:Y, rrelease:X:Y (an N point of the 320x200 frame), switch (the graphics
 * profile's chord), pad8, pad2 (KEYPAD-NAV: the keypad's 8 and 2 as a Mac gives them).  A chooser shows the slot
 * screen only while tokens are queued (else the file answers apply); a screen whose tokens run out is cancelled;
 * after `switch` the file answers apply to the same chooser.  0, or -1 for a bad token or a full queue (256
 * tokens). */
int hh_push_slot_input(const char *spec);
/* ---- extension SL (end) ---- */

/* fault capture: when hh_fault_jmp is set, host_fault longjmps there instead of exiting */
extern int hh_fault_count;
extern int hh_fault_kind;
extern uint32_t hh_fault_address;
extern uint32_t hh_fault_site;
extern jmp_buf *hh_fault_jmp;
extern char hh_fault_what[256];      /* the fault's message */

/* program exit capture: when hh_exit_jmp is set, host_exit longjmps there instead of exiting */
extern int hh_exit_count;
extern int hh_exit_code;
extern jmp_buf *hh_exit_jmp;

/* host allocations not yet freed (host_alloc minus host_free) */
extern long hh_live_allocs;
/* MODERN-24: host_par_run on the given number of threads (civ64.exe's Win32 pool; the pool's size is fixed at its
 * first run), or (0, 1, the default) the caller's thread alone, the calls in order */
void host_headless_par(int threads);
/* MODERN-26: 1: host_par_start on that pool too (test_pmod's compose begun on the pool); 0, the default: none */
void host_headless_par_async(int on);

/* frame hashes: presents counted, the last one's SHA-256 (screen then palette), and an optional
 * callback per present */
extern uint32_t hh_frame_count;
extern char hh_last_frame_sha[65];
extern void (*hh_frame_fn)(uint32_t index, const char *sha256hex);

/* the presented picture (extension S1; DESIGN.md 12): host_show calls counted; when hh_show_fn is
 * set, each one's presented frame hash (SHA-256 of W and H as 4-byte little-endian words, then
 * each XRGB pixel as the 4 bytes B, G, R, X) goes to it and to hh_last_show_sha */
extern uint32_t hh_show_count;
extern char hh_last_show_sha[65];
extern void (*hh_show_fn)(uint32_t index, const char *sha256hex, int32_t w, int32_t h);
/* the headless view: a cw x ch picture buffer handed to present_set_view (0 x 0: none); 0, or -1
 * when it cannot be allocated */
int hh_set_view(int32_t cw, int32_t ch);
const uint32_t *hh_view(int32_t *cw, int32_t *ch);

/* event trace (harness.c, P4-8): when set, host_play_sound reports "sound" (a = 1 for an
 * asynchronous sound, text = the file name, NULL to stop) */
extern void (*hh_trace_fn)(const char *kind, uint32_t a, uint32_t b, const char *text);

/* host_beep and host_message (both also written to stderr): counted, the last message's text kept
 * (extension D3: the refusal cadence of the player's profile switch, ext-d1-draft-A.md 10.2) */
extern uint32_t hh_beep_count;
extern uint32_t hh_message_count;
extern char hh_last_message[640];

/* the local date and time that the virtual DOS reports */
void hh_set_datetime(const HostDateTime *t);

/* frame dumps (--dump-frames DIR, under claude/port/build/frames/): every hh_dump_step-th present
 * is written as DIR\frame-NNNNN.bmp (8-bit, the presented palette); NULL: no dumps.  Presents
 * numbered below hh_dump_from (--dump-from N, default 0) are not written. */
extern const char *hh_dump_dir;
extern uint32_t hh_dump_step;
extern uint32_t hh_dump_from;
/* writes a w x h 8-bit BMP of a screen whose rows are w bytes apart; returns 0, or -1 on failure */
int hh_write_bmp(const char *path, const uint8_t *screen, int w, int h, const uint8_t *rgb256x3);

/* --dump-presented DIR (extension D3; ext-d1-draft-A.md 7.3, A-B8): host_present writes
 * DIR\presented-NNNNN.bmp (24-bit, the Windows frame, NNNNN the core frame) while the visible
 * profile shows the core frame; host_show writes DIR\tick-NNNNN.bmp at each TICK or VIEW show while
 * it does not (NNNNN counts those shows, hh_tick_dumps): 8-bit when present_shown_indexed gives the
 * visible frame's indices, else 24-bit.  NULL: no dumps. */
extern const char *hh_presented_dir;
extern uint32_t hh_tick_dumps;
/* writes a w x h 24-bit BMP of XRGB pixels (top-down rows); returns 0, or -1 on failure */
int hh_write_bmp24(const char *path, const uint32_t *px, int32_t w, int32_t h);

/* the cursor trace (extension D3; draft A 7.3, 8.5): host_set_cursor and host_set_cursor_pixels
 * count each call and, when hh_cursor_fn is set, describe it as presented.log's cursor line has it:
 * "game LEN sha256 SHA" (the RT_CURSOR bytes), "idc N", "pixels WxH hot X,Y sha256 SHA" (each pixel
 * as B, G, R, A) or "none" */
extern void (*hh_cursor_fn)(const char *desc);
extern uint32_t hh_cursor_count;

/* the game screen (host.h host_game_screen, FIDELITY F105): hh_game_view 1 (`--game-screen view`):
 * the view's size at the current scale; else hh_game_w x hh_game_h when set (`--game-screen WxH`);
 * else none (the screen stays 640x480) */
extern int32_t hh_game_w;
extern int32_t hh_game_h;
extern int hh_game_view;

#endif
