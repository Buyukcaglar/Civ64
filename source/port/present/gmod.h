/*
 * gmod.h - the graphics mod: a community tileset mod the player located, a folder or a ZIP (MOD-01..03; the user's
 * direction of 2026-11-02, docs/graphics-mods-modern-custom-plan-20261102.md 0.1..0.3, D1, D2; the record
 * docs/graphics-mods-record.md).  Portable C (DESIGN.md 1): host.h, res/zip.h, res/rscmerge.h, the DOS registry and
 * the Windows Birth's picture decoder; no game or mod byte is in the source or the binary.
 *
 * A mod holds a CivWin part, CivData0..4.rsc (each name once), and/or a CivDOS part, files named as the DOS game's
 * pictures and palettes (the PIC and PAL pins of present/dos/pdos_registry.c, each name once), found by name (ASCII
 * case ignored) anywhere in the folder or the ZIP; every other file is ignored (a readme, a sound).  A source with
 * neither part is refused.  The mod is read whole when the run starts, before the emulation, and kept for the run
 * (gmod_activate); a change needs a restart.
 *
 * The CivWin part (MOD-02, D1): when the host opens or reads civdataN.rsc and the mod has that file, it serves the
 * merged image of rsc_merge (res/rscmerge.h): each (type, id) from the mod when present and accepted, else the
 * original's.  Refused (the original kept, with a note): picture 'CvPc' 137 (the EARTH map), 'CvPc' 200 when it is
 * not 1472 x 400, a 'CvPc' picture that does not decode (pbs_cvpc_decode with colour base 0), and accepted resources
 * given up, the last first, while the merged file would not fit the core's image block (0x16E360 bytes).  A mod
 * file whose map cannot be read is refused whole.  The other files, and every file the mod lacks, stay the original.
 *
 * The CivDOS part (MOD-03, D2): the DOS store (pdos_assets.c read_pinned) takes a PIC or PAL file from the mod when
 * the mod has it, after the pinned original was read and checked as before, and keeps the mod's file only when it
 * decodes within the decoder's limits with the original's geometry (pdos_assets.c mod_overlay); else the original
 * stays, with a note.  EXE files, FONTS.CV and the texts never come from a mod.
 *
 * Without an active mod nothing here reads a file or changes a result.
 */
#ifndef CIV_PRESENT_GMOD_H
#define CIV_PRESENT_GMOD_H

#include <stddef.h>
#include <stdint.h>

#include "rscmerge.h"

enum { GMOD_NONE = 0, GMOD_WIN, GMOD_DOS };   /* what a file name is (gmod_kind) */
#define GMOD_WIN_FILES 5                      /* CivData0..4.rsc */
#define GMOD_MAX_FILES 256
#define GMOD_FILE_MAX (16u * 1024u * 1024u)   /* one file of a mod */
#define GMOD_NOTES 1536u

typedef struct GmodFile {
    char name[13];                  /* the game's spelling: "civdata4.rsc", or the DOS pin's name */
    int kind;                       /* GMOD_WIN or GMOD_DOS */
    int index;                      /* 0..4 for CivDataN.rsc; the DOS pin (PdosFileId) */
    uint8_t *data;                  /* host_alloc */
    uint32_t size;
} GmodFile;

typedef struct Gmod {
    GmodFile files[GMOD_MAX_FILES];
    int count;
    int ignored;                    /* the source's other files */
    /* gmod_finish: each CivWin file's map and, per reference, 1 when it may be used (the last of its (type, id),
     * not refused); bad[n] 1 when the file's map cannot be read (the file is not used) */
    RscMap map[GMOD_WIN_FILES];
    uint8_t *ok[GMOD_WIN_FILES];
    int bad[GMOD_WIN_FILES];
} Gmod;

/* What a file's last name component is: GMOD_WIN with *index 0..4 (civdata0.rsc .. civdata4.rsc), GMOD_DOS with
 * *index the pin (the name of a PIC or PAL pin), else GMOD_NONE; ASCII case ignored. */
int gmod_kind(const char *name, int *index);

void gmod_init(Gmod *m);
void gmod_free(Gmod *m);                       /* frees what the mod holds (gmod_init state after) */

/* One file of the source: name its last component, data its bytes (copied).  0 (a file of neither part is counted
 * in ignored), or -1 with a sentence in err: a second file of that name, an empty or too large file, a full mod. */
int gmod_add(Gmod *m, const char *name, const uint8_t *data, uint32_t size, char *err, size_t n);
/* Every file entry of a ZIP held in memory (res/zip.h): 0, or -1 with a sentence in err (the ZIP's own refusal, or
 * gmod_add's). */
int gmod_add_zip(Gmod *m, const uint8_t *zip, uint32_t size, char *err, size_t n);
/* After the files: refuses a source with neither part (-1 with a sentence in err), else checks the CivWin files'
 * resources (the notes say what is refused) and returns 0. */
int gmod_finish(Gmod *m, char *err, size_t n);
/* What the mod holds, one line for the player ("CivWin: civdata4.rsc. CivDOS: SP256.PAL, SP257.PIC."). */
void gmod_describe(const Gmod *m, char *out, size_t n);

/* The run's mod: m (gmod_finish done) is taken over, NULL removes it (the old one is freed).  Once at the start,
 * before the emulation and the DOS store; tests may change it between runs. */
void gmod_activate(Gmod *m);
const Gmod *gmod_active(void);

/* N when name is "civdataN.rsc" (ASCII case ignored, no folder) and the active mod has a usable civdataN.rsc; else
 * -1 (always -1 without an active mod). */
int gmod_rsc_index(const char *name);
/* A host's plain read of a file of the data directory: host_data_read's contract (host.h) */
typedef int (*GmodReadFn)(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size);
/* The image a host serves for civdataN.rsc (index from gmod_rsc_index): the original read whole through plain,
 * merged with the mod's file.  1 with *out (host_alloc) and *n; 0 when the original is to be served as it is (no
 * resource of the mod used, or the original unreadable: the host's own path then reports it). */
int gmod_rsc_read(int index, const char *name, GmodReadFn plain, uint8_t **out, uint32_t *n);

/* The active mod's file for DOS pin `pin` (its bytes and size), or NULL. */
const uint8_t *gmod_dos_file(int pin, uint32_t *size);

/* The run's notes: one sentence per refused file or resource, each once ("" when none). */
void gmod_note(const char *a, const char *b, const char *c);
const char *gmod_notes(void);
void gmod_notes_clear(void);
/* Replaces the notes (Options checks a candidate mod with its own notes, then puts the run's back). */
void gmod_notes_set(const char *text);

#endif /* CIV_PRESENT_GMOD_H */
