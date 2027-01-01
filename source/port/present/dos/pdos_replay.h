/*
 * pdos_replay.h - logical replay (extension D6b; design docs/verify/ext-d1-draft-B.md 8.1..8.4, 7.3
 * "Registration"; Choices B8, B9).  Content from the core, presentation from DOS (8.1): every logical primitive
 * and text probe of 8.2's table is a DROP bracket of the shadow engine (pdos_shadow.h) registered by this module
 * at reset (owner "replay", DOS rule set only).  At the primitive's entry its arguments, text and target kind are
 * read; at its exit the DOS primitive is drawn into the shadow of the target, only when the core drew something
 * there (PdosBracket.nevents > 0), so quirks that change whether something is drawn are the core's (the y-swap of
 * DrawAxisAlignedLine 11E8:0944, kind-0 points, diagonal lines) and quirks that change only how are not (the 511
 * clamp of FillRectLogical 11E8:05D4).  A flush made inside the bracket is applied after the DOS drawing (the
 * engine's PDOS_MAC_LEAVE_DRAWS, D4a second review S3 option a).
 *
 * The target kind (8.1, Choice B8): computed at the entry from the globals MapLogicalPointToPort 1220:0F2F reads
 * (g_currentDialogPort 1420:9948, g_cityTileDrawMode 1260:002C, the point, g_mapScrollX/Y 1408:00C6/00C4):
 * 3 dialog, 1 status panel (0 <= x < 200), 2 map (y >= 8, x >= 200), 0 nothing.  Under the observer the
 * computed kind is compared with 1220:0F2F's own result at its exit inside every primitive that calls it
 * (kind_checks, kind_mismatch: the Checked-only harness check ext_replay.py) and the mapped point with the
 * point it wrote (point_mismatch).
 *
 * Coordinates (8.3) by the target shadow's resolution: LOGICAL (a dialog's logical shadow) the logical point
 * itself for kind 3 and L(d) = floor((10 d + 9) / 16) for device values, exact preimages of ScaleLogicalX/Y
 * 11E8:0D81/0DA8 recorded within the bracket or its caller's first (Choice B9); MAP (D's map shadows, k 2) the
 * device point of the map rule ((x - 200) * 2 - scrollX, (y - 8) * 2 - scrollY) through a k = 2 port whose
 * origin carries the point's parity; HALF (the status element, 12) floor(d / 2) of the unscaled device point.
 * Kind 3 in city mode (OB9, D7) draws nothing (counted).  Colours (8.4): an EGA argument is the DOS index; a
 * system index equal to g_egaToSystemColor[c] (12D8:45BE) is c; a Windows game index goes through the scene
 * row's colour table (pdos_scene.h colours) or, failing that, to the nearest colour of the core palette's RGB in
 * the current DOS DAC (pdos_diag colour_nearest).
 *
 * Which scenes replay (deviation recorded in ext-D6b-record.md): none while a scripted scene row
 * (PDOS_RD_SCRIPT: intro, title, Birth, setup, names, Customize; movie text is not replayed, 8.2) is on the
 * scene stack, also under a ready replay row above it (the intro's picture dialog 148, row 25, and Play on
 * EARTH, row 5, are ready while area C's timelines draw them: pdos_seq.c); kinds 1 and 2
 * draw into the A surfaces' shadows that their owners claim (D's map shadows; the status element of D6e), and
 * a primitive inside another DROP bracket on the same surface (D's map macros, 7.3) is muted (counted); a
 * logical shadow (kind 3, device primitives in a dialog) is drawn, and made lazily (7.1), only while the
 * topmost non-R row is an N row with the REPLAY renderer that is ready (pdos_scene_set_ready, D7), so page 0
 * of a ready N scene is never drawn by a row whose renderer does not exist yet.  Extension D7k: nothing is drawn on
 * the leader screen's shadows (the leader window and port, pdos_leader_owns; counted `leader`), as on the city
 * screen's (D7d): their renderer draws page 0 and the boxes are re-skins.
 *
 * P0: reads through the query (w16q_* under the observer), writes presentation memory only, draws no random
 * number.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_REPLAY_H
#define PDOS_REPLAY_H

#include <stdint.h>

struct ObsProbe;
struct PdosSceneRow;

/* 8.4: a scene row's colour table (pdos_scene.h PdosColourMap): Windows game index -> DOS index */
struct PdosColourMap {
    uint16_t n;                       /* pairs */
    const uint8_t (*pair)[2];         /* {Windows index, DOS index} */
};

/* ---- the queries, injectable for tests ------------------------------------------------------------- */
typedef struct PdosReplayQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);    /* emulated memory: the bytes copied */
    uint32_t (*strn)(uint32_t vptr, char *dst, uint32_t max);  /* a NUL-terminated copy: its length */
    uint16_t (*ret_ax)(void);                                  /* AX at an exit probe */
    int (*dc_target)(uint16_t hdc, uint8_t *kind, uint16_t *key);   /* the surface a DC draws on */
    int (*logical_font)(uint32_t ra);  /* 10.1: the DOS font of logical text at a call site, 0: not drawn */
    int (*graf_font)(uint32_t graf);   /* the DOS font last set on a graf, 0: unknown (then font 1, 10.1) */
    int (*win_rgb)(uint16_t index, uint8_t rgb[3]);   /* the core palette's RGB of a Windows index: 1, or 0 */
    const struct PdosSceneRow *(*top)(void);          /* the topmost non-R scene row (pdos_scene_top_non_r) */
    int (*ready)(uint16_t row);                       /* pdos_scene_is_ready */
    int (*scripted)(void);                            /* 1: a PDOS_RD_SCRIPT row is on the scene stack */
} PdosReplayQ;
void pdos_replay_set_query(const PdosReplayQ *q);  /* NULL: the default; members left NULL keep theirs */

/* Registers the macro table (owner "replay", pdos_shadow_macros) and forgets the open frames, the
 * TruncateStringToLogicalWidth and TextBoxSetup records and the counters.  Called by the profile's reset after
 * the shadow engine's (pdos_profile.c). */
void pdos_replay_reset(void);
/* The frames (the entry reads of draft B 2.1 step 4): at an entry before pdos_shadow_on_probe (the macros'
 * targets read the frame), at an exit after it (the macros' leaves draw from it). */
void pdos_replay_on_probe(const struct ObsProbe *p);

/* ---- coordinates (8.3), pure ---------------------------------------------------------------------- */
int16_t pdos_scale_logical(int16_t v);             /* (int16_t)((long)v * 160 / 100), graphics.md 4.7 */
int32_t pdos_logical_of_device(int32_t d);         /* L(d) = floor((10 d + 9) / 16) */
/* MapLogicalPointToPort's kind and mapped point for (x, y) from the globals given (kind 3 city mode: *city 1) */
int pdos_replay_kind(int16_t x, int16_t y, uint32_t dialog, int16_t city, int16_t scroll_x, int16_t scroll_y,
                     int16_t *px, int16_t *py, int *city_out);

/* ---- diagnostics ---------------------------------------------------------------------------------- */
typedef struct PdosReplayDiag {
    uint32_t frames;                  /* primitive entries */
    uint32_t brackets[6];             /* brackets opened by target kind (0..3, 4 scaled, 5 device) */
    uint32_t draws;                   /* exits that drew */
    uint32_t nothing;                 /* exits whose bracket saw no event (8.1) */
    uint32_t muted;                   /* exits whose bracket had no leave: inside an outer DROP bracket on its
                                         surface (D's map macros, 7.3), or detached */
    uint32_t scripted;                /* entries in a scripted scene (not replayed) */
    uint32_t no_shadow;               /* no shadow of a resolution the kind may draw into */
    uint32_t no_scene;                /* a logical shadow outside a ready N replay row */
    uint32_t city;                    /* kind 3 in city mode (OB9) */
    uint32_t leader;                  /* extension D7k: a primitive on a shadow of the leader screen (pdos_scn_leader.h
                                         pdos_leader_owns): its renderer draws page 0, nothing is replayed */
    uint32_t pedia;                   /* extension D7h: the same for a shadow of the Civilopedia (pdos_pedia_owns) */
    uint32_t news;                    /* extension D7o (a D7i follow-up): a primitive while the discovery or the quiz
                                         runs (pdos_scn_news.h): its renderer draws page 0, nothing is replayed */
    uint32_t kind_checks[4];          /* MapLogicalPointToPort exits compared, by the computed kind */
    uint32_t kind_mismatch;           /* its result differed from the computed kind */
    uint32_t point_mismatch;          /* the point it wrote differed from the computed one */
    uint32_t preimages;               /* device values mapped by an exact preimage */
    uint32_t truncations;             /* texts drawn through pdos_truncate on their original */
    uint32_t text_boxes;              /* TextBoxDraw exits drawn */
    uint32_t font_none;               /* text whose DOS font is not drawn (10.1) */
    uint32_t lost;                    /* frames discarded: no room, or an exit lost under an outer one */
} PdosReplayDiag;
const PdosReplayDiag *pdos_replay_diag(void);
/* "replay frames .. kind_checks1 .. kind_mismatch .." for presentation-diag.log */
const char *pdos_replay_diag_line(void);

/* ---- extension D7b: a renderer's placement of the replayed primitives (BRIEF-d7 ruling 4: a primitive is moved
 * to its DOS position only where the listing shows the DOS layout differs; pdos_scn_report.c: the O14 reports'
 * positions, colours and pens per call site).  At the exit draw (8.1), after the bracket saw the core draw, the
 * hook gets the primitive's words as the replay would draw them (pdos_replay.c's forms: TEXT a[0..2] = x, y,
 * colour; LINE a[0..4] = x1, y1, x2, y2, colour; FILL and FRAME a[0..4] = x, y, w, h, colour; SPRITE and ICON
 * a[0..2] = x, y, index) and may change them; it returns 1 to draw them, 0 when the replay draws nothing (the
 * hook drew the DOS form itself into dst, or DOS has none).  Kept across pdos_replay_reset (a registration). */
typedef struct PdosReplaySite {
    uint16_t id;                      /* OBS_P_* of the primitive */
    uint32_t ra;                      /* its call site (the return address) */
    int16_t a[6];                     /* the form's words: changeable */
    const char *text;                 /* its text (the core's bytes, unfolded), "" none */
    int font;                         /* its DOS font (10.1) */
    uint8_t kind;                     /* the target kind (3: a dialog's logical shadow) */
} PdosReplaySite;
struct PdosShadow;
typedef int (*PdosReplayPlaceFn)(PdosReplaySite *s, struct PdosShadow *dst, void *ctx);
void pdos_replay_set_place(PdosReplayPlaceFn fn, void *ctx);      /* NULL: none */
PdosReplayPlaceFn pdos_replay_place(void **ctx);                  /* the registered one (tests) */
/* OPT-GFX-PC98-05 (docs/pc98-graphics-record.md 4.10): while on, a shadowed text (the forms of R:0182:0086 and its
 * centred variant) drawn on a port of k 2 is the PC-98's 1321:00AA: in [9CF2] one PC-98 pixel right of its place,
 * then in [BBF0] at it, its colour argument ignored (play's words: 1 and 0).  Set by the report scene while a report
 * shows on the PC-98 driver; kept across pdos_replay_reset (a registration) */
void pdos_replay_set_p98_shadow(int on);
/* ---- end of extension D7b ---- */

#endif /* PDOS_REPLAY_H */
