/*
 * pdos_text.h - the DOS text files (extension D2; design docs/verify/ext-d1-draft-E.md E.8;
 * docs/dos/FORMATS.md 3): line files read with fscanf("%[^\n]\n") on an "rt" stream (CREDITS.TXT,
 * STORY.TXT) and section files read by the DOS lookup R:1F4D:01AD (KING, HELP, ERROR, PRODUCE,
 * BLURB0..4), run read-only.  Raw bytes: no character translation, token substitution or line
 * breaking (those are drawing, area B / D7).  Mirrors gen/dos/texts.py.
 *
 * The "rt" stream (MS C run time, FORMATS 3): CR immediately followed by LF reads as LF, a lone CR
 * stays, the first 1Ah ends the stream.  A record is the bytes up to the next LF (at least one);
 * then all white space is skipped.  Because the translation is local, every record is one contiguous
 * range of the file whose bytes are exactly the record's: records point into the file.
 */
#ifndef PDOS_TEXT_H
#define PDOS_TEXT_H

#include <stdint.h>

#include "pdos_common.h"

#define PDOS_TEXT_RECORD_MAX 255u   /* the DOS buffer is 256 bytes: a longer record is refused */
#define PDOS_TEXT_SCAN_START 0x200u /* R:1F4D:02CD */
#define PDOS_TEXT_INDEX_BYTES 526u  /* the probed words 0..262 (texts.py INDEX_BYTES) */

typedef struct PdosRec {
    uint32_t off, len;          /* the record's file range */
} PdosRec;

/* The record of the stream starting at stream_start whose first byte is at *pos: 1 with its range
 * in *rec and *pos moved past it and the white space after it; 0 at the end of the stream or for an
 * empty match (fscanf's %[ fails). */
int pdos_text_record(const uint8_t *data, uint32_t size, uint32_t *pos, PdosRec *rec);

typedef struct PdosLines {
    const uint8_t *data;        /* the file, borrowed */
    uint32_t count;
    PdosRec *rec;               /* host_alloc */
} PdosLines;
/* PDOS_D_OK or PDOS_D_TEXT (a record of 256 bytes or more) */
int pdos_lines_parse(const uint8_t *data, uint32_t size, PdosLines *out);
void pdos_lines_free(PdosLines *l);

/* The DOS lookup R:1F4D:01AD steps 1..5 read-only (E.8.2): */
enum { PDOS_LOOKUP_NONE = 0, PDOS_LOOKUP_INDEX, PDOS_LOOKUP_SCAN };
typedef struct PdosLookup {
    int how;                    /* PDOS_LOOKUP_*: NONE = not found (-1) */
    uint32_t found;             /* the name record's file offset */
    uint32_t probes;            /* index words read */
    uint32_t after;             /* the stream position after the name record */
} PdosLookup;
/* name: name_len bytes, compared as C strings (strcmp).  The scan (step 4) walks scan[0..nscan),
 * the records from 0200h. */
void pdos_section_lookup(const uint8_t *data, uint32_t size, const uint8_t *name, uint32_t name_len,
                         const PdosRec *scan, uint32_t nscan, PdosLookup *out);

typedef struct PdosSection {
    PdosRec name;               /* the '*' record */
    int32_t records;            /* text records, or -1 (not found, or the name runs to the end) */
    PdosLookup lookup;
    const uint8_t *text;        /* each record followed by one space; NULL for -1 */
    uint32_t text_len;
} PdosSection;
typedef struct PdosSections {
    const uint8_t *data;        /* the file, borrowed */
    uint32_t size;
    uint32_t count;             /* every '*' record at offset 526 or later, in file order */
    PdosSection *sec;           /* host_alloc */
    uint8_t *text;              /* one block for all joined texts, host_alloc */
} PdosSections;
/* At activation: lists the names and runs the lookup and the text collection for each.  PDOS_D_OK
 * or PDOS_D_TEXT: a file shorter than 526 bytes, a record of 256 bytes or more, a stream from
 * 0200h whose first record is empty (the DOS scan would not advance), or a text that runs to the
 * end of the file (the DOS loop would not end, FORMATS 3.6). */
int pdos_sections_parse(const uint8_t *data, uint32_t size, PdosSections *out);
void pdos_sections_free(PdosSections *s);
/* name as the DOS callers pass it, '*' included: the number of text records and the joined text, or
 * -1 when not found */
int pdos_sections_find(const PdosSections *s, const char *name, const uint8_t **text, uint32_t *len);

#endif /* PDOS_TEXT_H */
