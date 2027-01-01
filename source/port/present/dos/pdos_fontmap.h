/*
 * pdos_fontmap.h - the Windows font id and call site to DOS font map (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 10.1, OPEN P14; DOS-PROFILE.md 2.4).  A table of rows (id range,
 * call site, DOS font) with a provenance string each, a lookup, and the tracker that follows the
 * font the core sets (SetCivFont 11E8:0B40, SetTextFontSizeColor 1068:1F7E).  The lookup is pure.
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_FONTMAP_H
#define PDOS_FONTMAP_H

#include <stdint.h>

struct ObsProbe;

enum PdosFontLabel { PDOS_FM_PROVED = 1, PDOS_FM_INFERRED, PDOS_FM_RULE };
#define PDOS_FONT_NOT_DRAWN 0           /* the DOS result of an id the DOS view does not draw */

typedef struct PdosFontRow {
    int16_t id_lo, id_hi;       /* the Windows font ids (SetCivFont's argument) the row covers */
    uint32_t ra;                /* the call site: the SetCivFont return address; 0 = any */
    int8_t dos;                 /* the DOS font 1..9; 0: the id itself (ids 1..8); -1: not drawn */
    uint8_t label;              /* PDOS_FM_* */
    const char *why;            /* where the row comes from (10.1, DOS-PROFILE 2.4) */
} PdosFontRow;

/* The rows, most specific first (a row with a call site beats one without). */
const PdosFontRow *pdos_fontmap_rows(int *n);

/* The DOS font for Windows font `id` set at call site `ra` (0: unknown).  Returns 1..9, or
 * PDOS_FONT_NOT_DRAWN.  *mapped is 1 when a row decides it; 0 when none does, then the result is
 * id -> id for 1..8 and font 1 otherwise, and pdos_diag font_unmapped is counted. */
int pdos_fontmap_lookup(int id, uint32_t ra, int *mapped);
/* ids 200..215 (the per-civ faces of the leader screen, 10.1): the DOS font 8 + b with 10 replaced by
 * 3, b the leader-font table's byte for the tribe.  The table is E's LEADER_FONT (extension D7k: set by
 * pdos_scn_leader's reset from the registry); until it is set every per-civ id is unmapped.
 * Extension D7k (B 10.1, OB8; ext-D4a F2): the tribe is the audience's, g_playerCivId[n] of the leader's
 * civ n (DOS DGROUP:D7F4[n], O6:17EA..181E), no longer id - 200: under the observer on_probe and
 * pdos_fontmap_logical read it (g_leaderCiv 1378:0058, g_playerCivId 12D8:4454) when a per-civ id is set
 * or read, and each note keeps the tribe it was set with; pdos_fontmap_set_leader_tribe sets it for
 * tests.  A per-civ id without a tribe (unreadable, outside 0..15) is unmapped. */
void pdos_fontmap_set_leader_table(const uint8_t *t16);
void pdos_fontmap_set_leader_tribe(int tribe);  /* -1: none */
int pdos_fontmap_leader_tribe(void);
int pdos_leader_font(uint8_t b);        /* 8 + b, 10 replaced by 3 */

/* The tracker (10.1 "Tracking the Windows id"; second review F2, extension D4b3): the font the core set
 * last on each graf.  Under the observer on_probe reads SetCivFont's (id) and SetTextFontSizeColor's
 * (id, size) arguments and the graf they set it on, g_graf 1420:9960 (a far pointer, read at the probe);
 * pdos_fontmap_note_on is its core, for tests.  PDOS_FM_GRAF_NONE: the graf is unknown (unreadable). */
#define PDOS_FM_GRAF_NONE 0u
#define PDOS_FM_SIZE_NONE (-1)          /* SetCivFont sets no size */
void pdos_fontmap_reset(void);
void pdos_fontmap_on_probe(const struct ObsProbe *p);
void pdos_fontmap_note_on(uint32_t graf, int id, int size, uint32_t ra);
/* note_on(PDOS_FM_GRAF_NONE, id, PDOS_FM_SIZE_NONE, ra) */
void pdos_fontmap_note(int id, uint32_t ra);
/* the DOS font of the id the last note set (any graf) at its call site; 0 before any note */
int pdos_fontmap_current(void);
int pdos_fontmap_current_id(void);
/* the DOS font of the id last set on `graf` (with that id and size, PDOS_FM_SIZE_NONE when the last
 * setter was SetCivFont); 0 when nothing was set on it (or it was forgotten: the tracker keeps the 8
 * grafs noted last) */
int pdos_fontmap_current_on(uint32_t graf, int *id, int *size);
/* Logical text (10.1): the Windows font id of the core's logical text is word +10h of *g_pScreenPort
 * (g_pScreenPort 1420:2990, a far pointer to g_screenPort 1420:297E; OF_ScreenPort_fontId 10h), read at
 * the text probe's entry.  pdos_fontmap_port_font maps such a word for the text's call site (pure);
 * pdos_fontmap_logical reads the word through w16q_* under CIV_OBSERVER, inside the observer's guard
 * (P0), and maps it: 0 with *id = 0 when unreadable (and without the observer). */
int pdos_fontmap_port_font(int word, uint32_t ra);
int pdos_fontmap_logical(uint32_t ra, int *id);
/* the coverage log: each (id, site) pair seen, with its count and the DOS font it mapped to */
int pdos_fontmap_seen_count(void);
int pdos_fontmap_seen(int i, int *id, uint32_t *ra, int *dos, uint32_t *count, int *mapped);

#endif /* PDOS_FONTMAP_H */
