/*
 * pdos_common.h - what every module of the DOS asset store shares (extension D2; design
 * docs/verify/ext-d1-draft-E.md E.11): the decoders' result codes, little-endian reads and the
 * presentation diagnostics of the store's accessors.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_COMMON_H
#define PDOS_COMMON_H

#include <stddef.h>
#include <stdint.h>

/* Decoder results (E.11).  Activation maps any of them to PDOS_E_FORMAT with pdos_decode_reason. */
enum PdosDecode {
    PDOS_D_OK = 0,
    PDOS_D_TRUNC,       /* a header or data word past the end of the file */
    PDOS_D_MZ,          /* an MZ header out of its bounds */
    PDOS_D_EXEPACK,     /* the EXEPACK header, a command or the packed relocations */
    PDOS_D_CHUNK,       /* a picture chunk refused (E.6.2) */
    PDOS_D_SIZE,        /* a picture's width or height */
    PDOS_D_LZW,         /* an LZW code whose result would depend on stale DOS state (E.6.2) */
    PDOS_D_FONT,        /* FONTS.CV's layout */
    PDOS_D_TEXT,        /* a text file's records or sections */
    PDOS_D_SHAPE,       /* the shape cut's table or its source pictures */
    PDOS_D_COUNT
};
const char *pdos_decode_reason(int d);

/* Presentation diagnostics: an accessor asked for something the store does not hold returns a
 * defined value (0, NULL or -1) and counts here, never faulting (design E.9.2, E.10.2; area A
 * forwards the counts to its diagnostic channel). */
enum PdosDiag {
    PDOS_DIAG_SHAPE_UNCUT = 0,  /* dos_shape_uncut: an entry the DOS program never fills */
    PDOS_DIAG_SHAPE_RANGE,      /* dos_shape_range: a family or index out of range */
    PDOS_DIAG_FILE,             /* an unknown file name or id, or a file of another kind */
    PDOS_DIAG_TABLE,            /* a table id or element out of range */
    PDOS_DIAG_FONT,             /* a font number, code or row out of range */
    PDOS_DIAG_TEXT,             /* a record index out of range */
    PDOS_DIAG_CLOSED,           /* an accessor called while the store is not open */
    /* area B's presentation counters (extension D4a; ext-d1-draft-B.md 4.1, 7.6, 14): they go to
     * presentation-diag.log with the store's, never into the emulation or the base trace */
    PDOS_DIAG_OOB,              /* oob: a drawing write or read outside its surface, dropped (4.1) */
    PDOS_DIAG_LOOP_CAP,         /* loop_cap: a DOS loop of 65536 passes stopped at the model's cap */
    PDOS_DIAG_NO_MEMORY,        /* no_memory: an allocation of the presentation refused (14) */
    PDOS_DIAG_SHADOW_FULL,      /* shadow_full: the 256 shadows are in use (7.1) */
    PDOS_DIAG_UNEXPLAINED,      /* unexplained: a drawing event no bracket, hook or rule explains (7.6) */
    PDOS_DIAG_RES_MISMATCH,     /* res_mismatch: a copy between shadows of different resolution (7.4) */
    PDOS_DIAG_MACRO_CONFIG,     /* macro_config: a macro without an exit phase or call-site row (7.3) */
    PDOS_DIAG_MACRO_FULL,       /* macro_full: the macro table or the owner table is full (7.3, 7.5) */
    PDOS_DIAG_BRACKET_DEEP,     /* bracket_deep: more than 32 open brackets (14) */
    PDOS_DIAG_EXIT_ORPHAN,      /* exit_orphan: a probe exit that no entry opened, or an open entry
                                 * whose exit was lost under an outer exit (7.3, 9.2) */
    PDOS_DIAG_SCENE_DEEP,       /* scene_deep: a push past 16 levels (9.2) */
    PDOS_DIAG_SCENE_CONFIG,     /* scene_config: a scene row whose call-site filter has no row (9.1) */
    PDOS_DIAG_FONT_UNMAPPED,    /* font_unmapped: a (font id, site) pair with no row in the map (10.1) */
    PDOS_DIAG_W_OVER_N,         /* w_over_n: a window over an N scene shown as the A frame (6.4) */
    PDOS_DIAG_ELEM_FULL,        /* elem_full: more than 16 element surfaces (14) */
    /* area C's counter (extension D4b1; ext-d1-draft-C.md C.5.7, C.11.6) */
    PDOS_DIAG_SEQ,              /* seq: a DOS sequence stopped by an unexpected order: a program that
                                 * set no wait or two, a helper outside a program, a runaway program
                                 * (PDOS_TL_RESUME_MAX), an unexpected core order (pdos_seq) */
    /* the shadow engine's robustness counter (extension D4b2b2; D4a second review S7, S9) */
    PDOS_DIAG_DETACHED,         /* detached: an open bracket whose target surface was freed or recycled
                                 * (S7), or that a macro re-registration closed (S9); it drops, records
                                 * and draws nothing more */
    /* the Birth auto-continue (extension D4b4; pdos_seq.h): a record, not a fault */
    PDOS_DIAG_AUTOCONTINUE,     /* autocontinue: a Birth skip the presentation gave the core */
    /* the filter stage's counters (extension D4c1; ext-d1-draft-C.md C.12, C.13.4, C.14.1) */
    PDOS_DIAG_ADAPT,            /* adapt: an action consumed because its translation could not be resolved
                                 * (no MenuZ item, window or visible point; a letter that would select
                                 * another item) */
    PDOS_DIAG_PEND,             /* pend: an action consumed whole because its later steps had no pending
                                 * translation to go to, or no room (C.13.4) */
    PDOS_DIAG_PAIR,             /* pair: a frame-1 release with no press or point to follow (C.12.2) */
    /* the pending translations' counter (extension D4c2; ext-d1-draft-C.md C.13.4, P22) */
    PDOS_DIAG_PEND_CANCEL,      /* pend_cancel: a pending translation cancelled without its rest (the 10 s
                                 * limit, its state lost, an overflow; not another user action) */
    /* the N-window binding's counter (extension D5a; draft B 7.2, D4a second review S4) */
    PDOS_DIAG_N_CLIP,           /* n_clip: an N window attached to page 0 whose logical client does not fit
                                 * in it (a part never shows); once per attach */
    /* the setup pages' counter (extension D5c; draft B 11.5, Choice B21) */
    PDOS_DIAG_SETUP_TEXT,       /* setup_text_diff: the core's Go Back text differs from the setup page's
                                 * (the Windows template constant): only its row redrawn */
    /* ---- extension D6b: the logical replay's counters (draft B 8.4, 8.5, 15.2) ---- */
    PDOS_DIAG_COLOUR_NEAREST,   /* colour_nearest: a replayed colour taken as the nearest of the Windows RGB in
                                 * the DOS DAC (8.4's last row; 0 for covered scenes) */
    PDOS_DIAG_PROV_UNKNOWN,     /* prov_unknown: a shape handle with no DOS counterpart drawn in a bracket:
                                 * nothing drawn (8.5) */
    /* ---- end of extension D6b ---- */
    PDOS_DIAG_COUNT
};
void pdos_diag_note(int which);
void pdos_diag_add(int which, uint32_t n);
uint32_t pdos_diag_count(int which);
/* extension D5f (BRIEF-d5.md ruling 8): the gate's counters by scene row.  With a row function set, every count of
 * unexplained, w_over_n, font_unmapped and (since D6b) colour_nearest and prov_unknown is also counted for the row
 * it returns at that moment (pdos_profile: the
 * row on top of the scene stack; for a picture dialog's row 25 the row below it, whose function opened the dialog;
 * 0 with an empty stack).  At most PDOS_DIAG_ROWS rows; later rows count as PDOS_DIAG_ROW_OTHER.  Cleared by
 * pdos_diag_reset; the function is kept. */
#define PDOS_DIAG_ROWS 32
#define PDOS_DIAG_ROW_OTHER 0xFFFFu
enum {
    PDOS_DR_UNEXPLAINED = 0,
    PDOS_DR_W_OVER_N,
    PDOS_DR_FONT_UNMAPPED,
    PDOS_DR_COLOUR_NEAREST,          /* D6b's counters (pdos_replay, pdos_prov) */
    PDOS_DR_PROV_UNKNOWN,
    PDOS_DR_COUNT
};
typedef uint16_t (*PdosDiagRowFn)(void);
void pdos_diag_set_row_fn(PdosDiagRowFn fn);
int pdos_diag_rows(void);                                   /* rows with a count, in order of their first count */
uint16_t pdos_diag_row_at(int i, uint32_t counts[PDOS_DR_COUNT]);   /* the row number, its PDOS_DR_* counts */
const char *pdos_diag_row_name(int which);                  /* PDOS_DR_* -> "unexplained", ... */
const char *pdos_diag_name(int which);
void pdos_diag_reset(void);
/* Inert presentation handoff; fresh input must wait for the next admitted
 * native owner. This query reads only the profile's cached policy result. */
int pdos_profile_handoff(void);
/* OPT-GFX-EGA-07: the run's DOS driver, 1 EGA (the style "dos-ega") or 0 VGA (the default), set before the profiles'
 * registration (civ64's start).  The DOS profile's reset selects it on both machines (pdos_ega_select), since the
 * composition's reset gives VGA, and the frame clock's period from it (pdos_set_frame_clk).  Fixed for the run, as
 * CIV.EXE chooses its driver once, at its start. */
void pdos_profile_set_ega(int on);
int pdos_profile_ega(void);
/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 7): the PC-98 driver for the run, 1 (the style "PC-98") or 0, set as
 * pdos_profile_set_ega.  The reset then gives the N machine the PC-98 driver's 640 x 400 pages (pdos_mach_set_p98),
 * both machines the 16-colour branches (vga 0; the A machine draws by EGRAPHIC's rules until task -04) and the frame
 * clock the PC-98's period; the N scenes' pictures are the PC-98 edition's (pdos_p98st.h). */
void pdos_profile_set_p98(int on);
int pdos_profile_p98(void);

static inline uint16_t pdos_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (uint16_t)(p[1] << 8));
}

#endif /* PDOS_COMMON_H */
