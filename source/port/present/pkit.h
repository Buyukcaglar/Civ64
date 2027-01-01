/*
 * pkit.h - MODERN-57: the Modern mod kit civ64 writes for people who make their own Modern packs (the user's direction
 * of 2026-11-14, docs/ext-MODKIT-record.md).  Portable C.
 *
 * The kit is a folder: index.html (one self-contained page: what a pack can supply, its catalog, and a pack check that
 * runs in the browser), ref/<item>.png (the Windows picture each item stands for, cut from the player's own
 * civdata0..4.rsc) and ctx/<item>.png (where the game showed it: a part of a screen with the item outlined, taken
 * from the screen's provenance words).  civ64 carries only the catalog (names, descriptions, rectangles, sizes;
 * present/pkit_catalog.inc, made by gen/modern/make_kit_catalog.py) and the page; every picture comes from the
 * player's files, so nothing original ships with civ64 or with a pack.
 *
 * The host writes the files (PkitSink).  pkit_shot_take copies the screen the core presented last with its words; it
 * needs the provenance on since the start (present_modern_prepare), as Modern does.
 */
#ifndef CIV_PRESENT_PKIT_H
#define CIV_PRESENT_PKIT_H

#include <stddef.h>
#include <stdint.h>

/* one item of the catalog (pkit_catalog.inc): what civ64 needs of it */
enum { PKIT_MK_NONE = 0, PKIT_MK_PIC = 1, PKIT_MK_TILE = 2, PKIT_MK_GLYPH = 3, PKIT_MK_MATERIAL = 4, PKIT_MK_CHROME = 5 };
enum { PKIT_ALPHA_OPAQUE = 0, PKIT_ALPHA_KEY = 1, PKIT_ALPHA_TOPLEFT = 2, PKIT_ALPHA_PIC_TOPLEFT = 3 };
typedef struct PkitItem {
    const char *safe;           /* the id with '/' as "__": ref/<safe>.png, ctx/<safe>.png */
    int16_t pic;                /* the CvPc picture (-1 none) */
    int16_t x, y, w, h;         /* its rectangle in the picture */
    int8_t alpha;               /* PKIT_ALPHA_*: which pixels the reference leaves transparent */
    int16_t key;                /* PKIT_ALPHA_KEY's colour index */
    int8_t mk;                  /* PKIT_MK_*: the provenance words that show it on a screen */
    int16_t mi;                 /* GLYPH: the face's FONT resource id, -1 the system font, -2 the chrome font;
                                   MATERIAL: the palette index; CHROME: the element (prov.h W16_CHROME_*);
                                   TILE: the terrain sheet's cell, row * 16 + column */
    int8_t file;                /* civdataN.rsc holding the picture for the reference (-1: no reference) */
} PkitItem;

/* the host's files: write rel (a '/' path in the kit folder, its folders made as needed): 0, or -1; exists: 1 when
 * rel is there */
typedef struct PkitSink {
    void *ctx;
    int (*write)(void *ctx, const char *rel, const uint8_t *data, size_t n);
    int (*exists)(void *ctx, const char *rel);
} PkitSink;

/* a screen and its words (pkit_shot_take, or a test's) */
typedef struct PkitShot {
    uint8_t *idx;               /* w x h palette indices */
    uint32_t *top;              /* w x h provenance words (prov.h) */
    int32_t w, h;
    uint8_t rgb[768];
} PkitShot;

typedef struct PkitStats {
    int items;                  /* the catalog's */
    int refs;                   /* references written */
    int ref_fail;               /* references whose picture could not be read */
    int ctx_new;                /* context pictures written now */
    int ctx_have;               /* items with a context picture in the folder (after this) */
    int ctx_seen;               /* items found on this screen */
    int write_fail;             /* files the host could not write */
} PkitStats;

int pkit_item_count(void);
const PkitItem *pkit_item(int i);

/* present.c, at each core present (inside the guard): the screen's bytes (they stay the w16 screen's) and its colours */
void pkit_note_present(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768);
/* the screen presented last and its words, copied (the guard taken when not inside): 0, or -1 (no screen yet, or no
 * provenance: Modern was never prepared in this run) */
int pkit_shot_take(PkitShot *s);
void pkit_shot_free(PkitShot *s);

/* index.html (the page with its catalog): 0, or -1 */
int pkit_write_page(const PkitSink *o, PkitStats *st);
/* ref/<item>.png for every item with a picture, from civdataN.rsc (host_data_read): 0 (st->ref_fail counts the
 * pictures that could not be read) */
int pkit_write_refs(const PkitSink *o, PkitStats *st);
/* ctx/<item>.png for every item the shot shows that has none yet: 0 */
int pkit_write_contexts(const PkitSink *o, const PkitShot *s, PkitStats *st);

#endif /* CIV_PRESENT_PKIT_H */
