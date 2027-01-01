/*
 * gmodlist.h - the list of graphics mods in the settings and their identities (CUSTOM-01, CUSTOM-02; the user's
 * direction of 2026-11-02, docs/graphics-mods-modern-custom-plan-20261102.md D7, D8; the record
 * docs/graphics-mods-record.md).  Portable C: host.h's allocation, platform/w16/sha256.h and present/gmod.h; no
 * file is read or written here (win64/civ64_locate.c reads and writes the list's file).
 *
 * The list (CUSTOM-01): any number of entries, each a mod's path (a ZIP or a folder, UTF-8) with its identity, and
 * one selected entry or none.  The run uses the selected entry's path as MOD-04's single remembered mod was used.
 * Its file is <per-user folder>\graphics-mods.cfg, beside civ64.cfg and in its syntax (UTF-8, "key=value" lines,
 * '#' comment lines, CR LF), rewritten whole by civ64:
 *
 *     version=1
 *     selected=N            the entry used, counted from 1; 0 or absent: none
 *     mod=<path>            one line per entry, in the list's order
 *     file=<sha256> <name>  the entry's identity, one line per member, after its mod= line
 *
 * Unknown keys and malformed lines are ignored and not written again; a file= line before any mod= line is ignored.
 * The list is its own file because civ64.cfg holds at most CIV64_CFG_LINES lines of CIV64_CFG_VALUE characters, so
 * neither the number of entries nor a Modern pack's identity would fit there.  MOD-04's single key graphics_mod
 * migrates: when it is set and the list's file does not exist, it becomes the list's first entry, selected
 * (gmodlist_migrate), and the key is removed from civ64.cfg at its next save.
 *
 * The identity (CUSTOM-02, D8): the set of (name, SHA-256 of the bytes) over the mod's relevant files.  Relevant:
 * for a CivWin or CivDOS mod, the files gmod_kind names (civdata0..4.rsc, the DOS PIC and PAL pins), each named by
 * its last path component in ASCII lower case; for a Modern-format pack (manifest.json with "civ64-modern-pack",
 * docs/modern-pack-format.md), MODERN-03c: manifest.json and the files it references (pmod.h pmod_manifest_files:
 * every file, files, tint, atlas, cells, font_file and sheet), each named by its path relative to the manifest's
 * folder in ASCII lower case with '/' (gmodid_add_path), so that two packs differing only in files the manifest does
 * not reference (a readme, sources) are the same pack, and a referenced file missing from the pack is left out.
 * Adding a mod whose identity is a subset of, or equal to, an entry's
 * is refused: "This mod is already in the list as <entry name>." (the entry's last path component).  An entry whose
 * identity is not known (empty: a migrated mod that has not opened since) contains nothing, and an empty identity is
 * never called a duplicate.
 */
#ifndef CIV_PRESENT_GMODLIST_H
#define CIV_PRESENT_GMODLIST_H

#include <stddef.h>
#include <stdint.h>

#include "gmod.h"

#define GMODLIST_FILE "graphics-mods.cfg"

typedef struct GmodIdItem {
    char *name;                     /* host_alloc: the last path component, ASCII lower case */
    uint8_t sha[32];
} GmodIdItem;

typedef struct GmodId {
    GmodIdItem *items;              /* host_alloc; sorted by (sha, name) without repeats when sorted is 1 */
    uint32_t count, cap;
    int sorted;
} GmodId;

typedef struct GmodEntry {
    char *path;                     /* host_alloc, UTF-8 */
    GmodId id;                      /* sorted */
} GmodEntry;

typedef struct GmodList {
    GmodEntry *entries;             /* host_alloc */
    uint32_t count, cap;
    int selected;                   /* the entry used, -1: none */
} GmodList;

/* ---- identities (CUSTOM-02) ---- */
void gmodid_init(GmodId *id);
void gmodid_free(GmodId *id);                  /* gmodid_init state after */
void gmodid_copy(GmodId *dst, const GmodId *src);   /* dst (initialized) replaced by a sorted copy of src */
/* One member: name any path (its last component after '/', '\' or ':' is taken, ASCII lower case), sha its
 * digest.  A member already present is not repeated. */
void gmodid_add(GmodId *id, const char *name, const uint8_t sha[32]);
/* The same with the digest of data[0..n). */
void gmodid_add_data(GmodId *id, const char *name, const uint8_t *data, size_t n);
/* MODERN-03c: one member named by a relative path (a Modern pack's file): '\' turned into '/', ASCII lower case. */
void gmodid_add_path(GmodId *id, const char *path, const uint8_t sha[32]);
/* The identity of an opened CivWin or CivDOS mod (gmod_finish done): its files' names and bytes, added to id. */
void gmodid_of_gmod(GmodId *id, const Gmod *m);
/* Sorts and removes repeats (the readers below do it on a copy when needed). */
void gmodid_sort(GmodId *id);
/* 1 when every member of a is a member of b (a empty: 1), else 0. */
int gmodid_subset(const GmodId *a, const GmodId *b);
/* CUSTOM-03: what the mod of an identity is, from its members' names: GMODID_MODERN when a member is manifest.json
 * (a Modern pack's root; gmodid_add_path names it so), else GMODID_CIVWIN for a civdata0..4.rsc member and
 * GMODID_CIVDOS for a DOS PIC or PAL pin's name, both when it has both; 0 for an empty identity (a migrated entry
 * not opened yet) or no such member. */
#define GMODID_CIVWIN 1
#define GMODID_CIVDOS 2
#define GMODID_MODERN 4
int gmodid_kind(const GmodId *id);

/* ---- the list (CUSTOM-01) ---- */
void gmodlist_init(GmodList *l);
void gmodlist_free(GmodList *l);               /* gmodlist_init state after */
void gmodlist_copy(GmodList *dst, const GmodList *src);   /* dst (initialized) replaced by a deep copy */
/* The name the player knows an entry by: its path's last component (a trailing separator ignored), into out. */
void gmodlist_entry_name(const char *path, char *out, size_t n);
/* The first entry whose identity contains id (a non-empty identity), or -1. */
int gmodlist_find(const GmodList *l, const GmodId *id);
/* The entry of path (ASCII case ignored, '/' and '\' alike, a trailing separator ignored), or -1. */
int gmodlist_index_of_path(const GmodList *l, const char *path);
/* Appends an entry (path non-empty; id copied): its index, or -1 with a sentence in err when gmodlist_find finds
 * id ("This mod is already in the list as <entry name>.") or the path is empty.  The selection is unchanged. */
int gmodlist_add(GmodList *l, const char *path, const GmodId *id, char *err, size_t n);
/* Removes entry i (the selection follows its entry; the removed one selected: none).  0, or -1 for a bad i. */
int gmodlist_remove(GmodList *l, int i);
/* Selects entry i, or none for -1: 0, or -1 for a bad i (the selection unchanged). */
int gmodlist_select(GmodList *l, int i);
/* The selected entry, or NULL. */
const GmodEntry *gmodlist_selected(const GmodList *l);
/* Replaces entry i's identity by a copy of id: 0, or -1 for a bad i. */
int gmodlist_set_id(GmodList *l, int i, const GmodId *id);

/* MOD-04's single remembered mod into the list (the migration): when the list's file does not exist (present 0),
 * the list is empty and old_path is not empty, old_path becomes the first entry, with id (may be NULL: not known),
 * and is selected: 1.  Otherwise nothing changes: 0. */
int gmodlist_migrate(GmodList *l, int present, const char *old_path, const GmodId *id);

/* The list's file (the header's syntax): host_alloc'd text, its length in *len (no terminator counted). */
char *gmodlist_format(const GmodList *l, uint32_t *len);
/* The list's file text[0..len) into l (emptied first; a UTF-8 byte-order mark, LF or CR LF line ends). */
void gmodlist_parse(GmodList *l, const char *text, size_t len);

#endif /* CIV_PRESENT_GMODLIST_H */
