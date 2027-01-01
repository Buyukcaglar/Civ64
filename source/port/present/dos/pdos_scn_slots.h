/*
 * pdos_scn_slots.h - the DOS Save/Load slot screens (extension SL; the user's direction of 2026-10-16, STATUS.md
 * "User directions" about 10:10 and 10:20; SCENES 7.2; DOS-PROFILE rows 4 and 29; FIDELITY F182).
 *
 * With the DOS graphics visible, the core's two game choosers show the DOS program's slot screens instead of the
 * host's file chooser: Load a Saved Game (LoadGameFromFileDialog 1130:000E, call site 11E0:0802, row 4) as the
 * DOS program's O11:0000 and Save Game during play (SaveGameAsDialog 1198:00A3's ShowSaveFileDialog 1098:26D4,
 * call site 1198:0178, row 29) as its O11:036A.  The replay's chooser (ShowSaveFileDialog from 1180:00A7, row
 * 125) and every chooser of the Windows graphics stay the host's.
 *
 *   - The ten slots are the ten newest .SAV files of the data folder, whatever their names, newest first (the last
 *     write time, ties by name ignoring ASCII case); fewer files leave empty slots at the end.  DOS's fixed
 *     CIVIL0..9.SVE names are not used (the user's direction).
 *   - Each line is O11:0103(name, 1)'s description from the file's own header: " " + FAME_RANKS[difficulty] + " "
 *     + the leader's name + ", " + the civilization's plural + "/" + |year| + " BC" or " AD" (O11:0191..02CF), an
 *     empty slot " (EMPTY)" (O11:02D1); the strings are DGROUP's (SL_TEXT, FAME_RANKS).  The header is read as the
 *     core reads the file (CivLoadGame 10F8:0000: a file of 18DE0h bytes is a DOS image as it is, otherwise the
 *     RLL decode of RLLDecode 10F8:040A of at most 1A2BAh bytes must give 1A2BAh, 1A2B8h or 18DE0h bytes; a
 *     negative first word is the Windows layout's version word): Windows layout human +4, year +0Ah, difficulty
 *     +0Ch, leaders +12h and plurals +112h (32 bytes each); DOS layout +2, +8, +0Ah, +10h (14 bytes each), +80h
 *     (12 bytes each) (structs/misc.md 3).  A name is its bytes to the first NUL, at most the DOS field less its NUL
 *     (13 and 11 characters), folded to DOS-drawable bytes (pdos_fold, DOS-PROFILE 0.6 rule 8).  A file that
 *     cannot be read, or whose header the core would reject or that has a human or difficulty out of range, shows
 *     " " + its name instead (no DOS counterpart: DOS shows only its own files).
 *   - The screen (page 0 of the N machine, in font 1, the port's font restored after): Load: O11:05F8's fill
 *     (0, 0, 320, 200) in colour 15 (O11:0615..062E), no border (DGROUP:681A = 1, O11:0006); Save: the same fill,
 *     the ornamental border R:0866:260E (DGROUP:681A = 0, O11:0370..0375, O11:0631..0638; its tile choice from the
 *     effect "border"'s generator, B 9.3) and the fill (8, 8, 304, 184) in colour 15 (O11:0754..076E).  The drive
 *     prompt itself (O11:05F8's text, letters, "No Disk" box) is skipped (the user's direction).  Then the menu
 *     R:0238:0008(BA06, 48, y) of the header (Load: SL_LOAD_HEAD, DGROUP:41B0, O11:0029; Save: SL_SAVE_HEAD,
 *     DGROUP:41F4, O11:0391) and the ten lines: Load at y 65 (O11:0087), Save at y 33 (O11:03F5), both odd, so
 *     frameless.  Save shows ten slots, not DOS's four (O11:03A1..03C6), by the user's "the same slots".
 *   - The highlight starts on item 0 (Load: DGROUP:2F9A is -1) or, for Save, on the slot of the file last chosen
 *     on a slot screen of this run (O11:03C8..03DB: DGROUP:E168, which Load sets to -1 when cancelled or empty,
 *     O11:009A..00A6, and Save keeps when cancelled), else item 0.
 *   - Input is R:1D05:0031's: Up and Down without wrap (R:1D05:0368..0374, 020B..0214); Return and Space choose
 *     (R:1D05:01EB..01FD, 0377); Escape returns -1 (R:1D05:0200, 0392); Alt+H chooses (R:1D05:03E3, 0386; the
 *     help flag DGROUP:2F9C, which O11 does not read); Alt+V toggles DOS's sound flag (R:1D05:039A: nothing in
 *     civ64, consumed); every other key searches the items' hotkeys from the next item (R:1D05:03FD..03E0, 01C8:
 *     selects only).  A button press starts tracking (R:1D05:0177..0187): the highlight follows the row under the
 *     pointer (R:1D05:018A..01BF), and the release chooses that row, or returns -1 with none (R:1D05:01CD..01D9,
 *     0337..0346, 0450).  A release without a press on the screen is ignored (R:1D05:003E: R:0403:4545 waits for
 *     the buttons first).  The VGA confirmation wait (R:1D05:043D: R:0182:0134(14h)) is omitted, as for the title.
 *   - Load: an empty slot, or -1, cancels (O11:009A..00A6; the core shows the title again); a used slot returns its
 *     file.  Save: -1 cancels; a used slot returns its file, which is overwritten without a question (DOS asks
 *     none, O11:036A..04E6); an empty slot returns the first CIVILn.SAV (n from 0) that no .SAV file of the folder
 *     has.  O11:04EF's "save in progress" box and O11:042E..04CD's result box with its key wait are not shown:
 *     the core's own save and its messages follow (DOS-PROFILE 1.6).
 *   - Save in play: the N machine shows the play palette while the screen shows (the A machine's DAC copied,
 *     pdos_dac_copy_range), and page 0 and the N DAC are restored at ShowSaveFileDialog's exit, as R:0866:25B6 and
 *     25D7 save and restore the screen around O11:036A (page 1 is not used: a private copy).
 *   - The pointer is shown while the screen takes input (O11:0076, O11:03E4): the sequencer's hidden rule is lifted
 *     (pdos_profile.c).
 *
 * The screen is drawn when present_slots_begin (present/slots.h) asks for it inside the core's chooser, from the
 * back end's modal loop (host input, not a core event): only with the DOS profile visible and between the entry and
 * exit probes of the two choosers above (pdos_slots_on_probe, a probe step: the chooser's kind, the border's effect
 * instance, so that its ordinal never depends on visibility).  Its rows (4 and 29, class N) are ready from the draw
 * to the chooser's exit.  The files are listed and read through host_data_list and host_data_read (read only).  No
 * emulation reads or writes beyond the probes' ids and return addresses, no clock, never g_randSeed (P0).
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_SLOTS_H
#define PDOS_SCN_SLOTS_H

#include <stddef.h>
#include <stdint.h>

#include "host.h"
#include "pdos_ui.h"

struct ObsProbe;

/* ---- code immediates (C.5.5), each with its listing address ------------------------------------------------- */
#define PDOS_SLOTS_N 10              /* O11:0070: cmp 0Ah, slots 0..9 (Save: O11:03C2 has 4; the user's ten) */
#define PDOS_SLOTS_DOS_SAVE_N 4      /* O11:03C2: cmp 4 (recorded, not used) */
#define PDOS_SLOTS_X 0x30            /* O11:007F, O11:03ED: R:0238:0008(BA06, 48, y) */
#define PDOS_SLOTS_LOAD_Y 0x41       /* O11:007B: 65 */
#define PDOS_SLOTS_SAVE_Y 0x21       /* O11:03E9: 33 */
#define PDOS_SLOTS_SCREEN 15         /* O11:0615..062E: R:0000:0BFA(0, 0, 320, 200, 15) */
#define PDOS_SLOTS_IN_X 8            /* O11:0754..076E: R:0000:0BFA(8, 8, 304, 184, 15) */
#define PDOS_SLOTS_IN_Y 8
#define PDOS_SLOTS_IN_W 0x130
#define PDOS_SLOTS_IN_H 0xB8
#define PDOS_SLOTS_FONT 1            /* the DOS program's port font (O2:015E); O11 sets none (inferred) */
#define PDOS_SLOTS_LEADER 14         /* O11:01F0..0220: 14 bytes at 10h + 14 h */
#define PDOS_SLOTS_CIV 12            /* O11:0233..0263: 12 bytes at 80h + 12 h */
#define PDOS_SLOTS_LINE 64           /* a line's bytes (DGROUP:BA06 holds the whole text in DOS) */
#define PDOS_SLOTS_FILES 1024        /* the .SAV files listed at most */
#define PDOS_SLOTS_FREE_MAX 999      /* CIVIL999.SAV: the largest 8.3 name of the form */
#define PDOS_SLOTS_FILE_CAP 0x40000u /* a .SAV file read at most (an RLL image of 1A2BAh bytes is smaller) */
#define PDOS_SLOTS_IMAGE 0x1A2BAu    /* CivLoadGame 10F8:0028: the image's capacity */
#define PDOS_SLOTS_IMAGE_W1 0x1A2B8u /* 10F8:00FF..0117: the accepted lengths */
#define PDOS_SLOTS_IMAGE_DOS 0x18DE0u
#define PDOS_SLOTS_ROW_LOAD 4u       /* DOS-PROFILE rows */
#define PDOS_SLOTS_ROW_SAVE 29u
/* the core's choosers: the return addresses of their calls (OBS_CALLSITES) */
#define PDOS_SLOTS_RA_LOAD 0x11E00807u   /* LoadGameFromFileDialog@11E0:0802 */
#define PDOS_SLOTS_RA_SAVE 0x1198017Du   /* ShowSaveFileDialog@1198:0178 (SaveGameAsDialog) */

/* SL_TEXT's strings (DGROUP:41D7, 7 in a row) */
enum { PDOS_SLT_SP1 = 0, PDOS_SLT_SP2, PDOS_SLT_COMMA, PDOS_SLT_SLASH, PDOS_SLT_BC, PDOS_SLT_AD, PDOS_SLT_EMPTY,
       PDOS_SLT_COUNT };

enum { PDOS_SLOTS_NONE = 0, PDOS_SLOTS_LOAD = 1, PDOS_SLOTS_SAVE = 2 };

/* ---- the model (pure) ------------------------------------------------------------------------------------------ */
/* the ten newest of n files into out (newest first: mtime descending, then the name ignoring ASCII case, then the
   name as it is); returns how many (at most PDOS_SLOTS_N) */
int pdos_slots_order(const HostDataFile *in, int n, HostDataFile out[PDOS_SLOTS_N]);
/* the first CIVILn.SAV (n = 0..999) that none of the n names is (ASCII case ignored): 1, or 0 when none */
int pdos_slots_free_name(const HostDataFile *in, int n, char out[13]);
/* RLLDecode 10F8:040A of n bytes into at most cap: a control byte below 80h repeats the next byte that many times
   (0: none, the byte still read), one of 80h or more copies (byte - 80h) bytes; a run that would pass cap ends the
   decoding (10F8:04C5); an input that ends inside a run ends it too (the core reads on, findings C19).  Returns
   the bytes written. */
size_t pdos_slots_decode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap);

typedef struct PdosSlotHeader {
    int16_t human, year, difficulty;
    uint8_t dos;                     /* 1: the DOS layout */
    uint8_t leader[PDOS_SLOTS_LEADER];   /* to the NUL, at most 13 bytes, as in the file (unfolded) */
    uint8_t civ[PDOS_SLOTS_CIV];         /* at most 11 */
} PdosSlotHeader;
/* the header of a .SAV file of n bytes (scratch: PDOS_SLOTS_IMAGE bytes for the decoding): 1, or 0 when the core
   would reject the file or the human player (0..7) or the difficulty (0..4) is out of range */
int pdos_slots_header(const uint8_t *file, size_t n, uint8_t *scratch, PdosSlotHeader *h);
/* a slot's line without its line feed into buf (NUL-terminated within cap): h's description, or " (EMPTY)" for
   h NULL and name NULL, or " " + name for h NULL and a name; returns the length */
size_t pdos_slots_line(const PdosSlotHeader *h, const char *name, uint8_t *buf, size_t cap);

/* ---- the view -------------------------------------------------------------------------------------------------- */
typedef struct PdosSlot {
    char name[13];                   /* the file, "" an empty slot */
    uint8_t described;               /* 1: the line is the header's description */
    uint8_t line[PDOS_SLOTS_LINE];
} PdosSlot;

/* the input kinds (the bridge, present/slots.c, converts host events) */
enum { PDOS_SLOTS_IN_UP = 1, PDOS_SLOTS_IN_DOWN, PDOS_SLOTS_IN_CHOOSE, PDOS_SLOTS_IN_ESCAPE, PDOS_SLOTS_IN_ALT_H,
       PDOS_SLOTS_IN_ALT_V, PDOS_SLOTS_IN_HOTKEY, PDOS_SLOTS_IN_PRESS, PDOS_SLOTS_IN_MOVE, PDOS_SLOTS_IN_RELEASE };
typedef struct PdosSlotsIn {
    uint8_t kind;                    /* PDOS_SLOTS_IN_* */
    uint8_t key;                     /* HOTKEY: the DOS key's low byte (0 for a key without a character) */
    uint8_t right;                   /* PRESS: the right button (the help flag DGROUP:2F9C) */
    uint8_t held;                    /* RELEASE: a button is still down */
    int16_t x, y;                    /* PRESS, MOVE, RELEASE: the N point (-1, -1: not on the N frame) */
} PdosSlotsIn;
/* pdos_slots_input's results */
enum { PDOS_SLOTS_CANCEL = -1, PDOS_SLOTS_GOING = 0, PDOS_SLOTS_CHOSEN = 1 };

void pdos_slots_reset(void);         /* the profile's reset: no chooser, no screen, E168 = -1 */
/* the probes of the two choosers (entry: the kind and the border's instance; exit: the screen's end, Save's page 0
   and DAC restored, the row not ready) */
void pdos_slots_on_probe(const struct ObsProbe *p);
int pdos_slots_pending(void);        /* PDOS_SLOTS_LOAD or _SAVE between a chooser's entry and exit, else NONE */
/* the screen of the pending chooser drawn (the files listed and read now): 1, or 0 with none pending */
int pdos_slots_open(void);
/* one input while the screen is open: PDOS_SLOTS_GOING; PDOS_SLOTS_CHOSEN with name (an 8.3 name); or
   PDOS_SLOTS_CANCEL.  The screen stops taking input after a result. */
int pdos_slots_input(const PdosSlotsIn *in, char name[13]);
void pdos_slots_close(void);         /* the chooser call ends: no more input (the screen stays to the exit) */
int pdos_slots_live(void);           /* open and taking input */
int pdos_slots_shown(void);          /* drawn, until the chooser's exit */
const PdosSlot *pdos_slots_slots(void);     /* the ten slots as drawn */
const PdosMenuBox *pdos_slots_box(void);

/* the test seams (NULL: the default, host_data_list and host_data_read) */
typedef int (*PdosSlotsListQ)(const char *ext, HostDataFile *out, int max);
typedef int (*PdosSlotsReadQ)(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size);
void pdos_slots_set_query(PdosSlotsListQ list, PdosSlotsReadQ read);

#endif /* PDOS_SCN_SLOTS_H */
