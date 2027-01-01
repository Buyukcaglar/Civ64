/*
 * pdos_scn_news.h - the DOS newspaper, New Cabinet, the discoveries and the quiz (extension D7i; docs/verify/BRIEF-d7.md
 * unit D7i, decisions 5 and 6, rulings 3, 5, 6, 15; docs/dos/SCENES-PLAY.md 7.7, 7.10, 7.11, 7.15; DOS-PROFILE.md rows
 * 23, 24, 26, 101, 119, P7, T20, E18, F1..F5; DOS listings build/dos/disasm/ovl21.lst O21:0000, ovl05.lst O5:1BA2,
 * root.lst R:0ADE:1584..19FB, ovl16.lst O16:0000).
 *
 * The DOS drawing, pure (the machine, the pictures and the texts are the caller's; no emulation, no clock):
 *   - the newspaper O21:0000(city): (0, 0, 320, 100) filled 15 (O21:008C), font 4, the rules (1, 1)..(318, 1),
 *     (0, 35)..(319, 35), (1, 1)..(1, 35), (318, 1)..(318, 35), (0, 97)..(319, 97) in colour 0 (O21:00AD..013A), the
 *     fill (8, 3, 304, 20) in 15 (O21:00CD); except with -2 the torn edge: the shape DGROUP:DF0C (SPRITES 6.5,
 *     pdos_shape(PDOS_SH_NEWS, 0)) drawn transparent (G#6) at (20 k, 100 - random(2)) for k = 0..15 (O21:014D..017D;
 *     the presentation-local generator pdos_rand, B11, DOS-PROFILE 0.6 rule 2); the headline (DGROUP:BA06) wrapped
 *     by R:1F4D:0088(40, 16, 40, 0) (O21:018E); font 5, the name centred at (160, 11) in colour 0 (O21:0270), and
 *     when its width is below 200 the two ornaments DGROUP:5147 at (8, 11) and 514B at (268, 11) (O21:022C..025E;
 *     the registry's NEWS_ORNAMENT); font 3, the corner tag at (6, 3) and (272, 3) (O21:0308, 031F); font 1, the
 *     price at (272, 28) (O21:0354) and the date at (8, 28) (O21:0380); font 2, the slogan centred at (160, 3)
 *     (O21:03D4); font 1 again; with a mode other than -2 the box "Press any key to continue." (DGROUP:5181, the
 *     registry's NEWS_PRESS) of R:1D05:0018 at (80, 128) (O21:03F7).  Ruling 6: the texts are the core's (its name
 *     form, tag and date), the slogan DOS's KING.TXT section of the core's name ("NEWS" + its letter, D6fSd's
 *     pairing by name), else the core's text;
 *   - New Cabinet O5:1BA2: the newspaper(-2), then (0, 100, 320, 100) filled 15 (O5:1C38), font 6, the title
 *     centred at (160, 102) in colour 0 (O5:1C58), font 2, the four GOVT portraits of page 2 (160 + 40 i, 140, 40,
 *     60) to (20 + 80 i, 118) (O5:1CBB) with the advisors' titles (DGROUP:2FAC[i], REPORT_CAPTIONS 3 + i) without
 *     their last character (O5:1CDC..1CE6) centred at (80 i + 40, 180) for even i, 186 for odd i (O5:1CEB..1CFA);
 *   - the discovery R:0ADE:1584 (DISCOVR1.PIC, DISCOVR2.PIC by the core's template 146 / 147, CORR 11): the
 *     picture to page 0 (R:0ADE:1738..1784) with its own palette at once (R:1FA1:026C, R:0ADE:1764), the text box of
 *     R:0238:0008 (R:1D05:0018, draw only) at (96, 1), (96, 25) with DISCOVR2 (R:0ADE:188B), font 6 with DISCOVR1
 *     only (R:0ADE:1861..1869; DISCOVR2 keeps the font in effect, 1), the advance's ICONPG cell (O8:16C4's first
 *     match in ICONPG_ADVANCE; ICONPG<1 + cell / 9>.PIC, (111 (cell mod 3) + 1, 69 ((cell mod 9) div 3) + 1, 110,
 *     68) through O8:16F7 centred at (174, 96), (174, 87) with DISCOVR2, opaque; R:0ADE:18A4..1931), then the fade
 *     from that palette to pdos_recipe_discovery (DISCOVRn.PAL 0..84 over ICONPG1.PAL) in 30 steps, 180 frames
 *     (R:0ADE:197C..198C; the caller's timeline, TX).  The sentence's words are DOS's (DGROUP:22CC " scientists",
 *     22D8 " wise men", 22E2 the middle with its two line feeds, 22FD "!" and its line feed; the registry's
 *     DISCOVERY_TEXTS; R:0ADE:178C..1849), the names the core's (the adjective of its g_civAdjectives, the advance
 *     as the core words it, put in DOS's spelling by D7g's pdos_r_dos_advance);
 *   - the quiz O16:002C (O16:0000 runs at most two): the screen filled with 0FDh (O16:00F8), iconpg1.pal through
 *     R:1DC4:047D (pdos_recipe_pedia with DGROUP:6B34 from SP256.PAL; O16:0104), the title centred at (160, 8) in
 *     colour 0 (O16:011B), the KING.TXT section *QUIZ or *QUIZ2 by R:1F4D:044F and R:1F4D:0088(99, 48, 24, 12)
 *     (O16:0137..014F), Y0 the y it returns + 8 (O16:0157), the two question lines (DGROUP:4A61, 4A93; the
 *     registry's QUIZ_TEXTS) at (24, Y0) and (24, Y0 + 8) in colour 0 (O16:016B, 0185), the cell of the asked
 *     advance through O8:16F7 centred at (58, Y0 + 64) (O16:01CE), the manual pages centred at (62, 184) in
 *     colour 0 (O16:0266), the fill (100, Y0 + 32, 32, 64) under the answers (O16:042C), the answers box of
 *     R:1D05:0018 at (100, (Y0 + 32) | 1) (O16:0442: an odd y, frameless), then *CORRECT in colour 9 or *INCORRECT
 *     in colour 12 at (48, 24) over the fill (24, 24, 280, 48) (O16:047F..0497, 04DA..04F2).  O16 never sets a
 *     font: the font in effect (1).
 *
 * The run (pdos_profile.c; the shadow owner "report" of pdos_scn_report.c asks pdos_news_claim, no owner of its own):
 *   - row 101 (ShowNewspaper 1138:0000 with a mode other than -2): ruling 5 (decision 5, proposal (c)): over the A
 *     frame the newspaper is DOS's form on the A canvas at 2x: the strip (0, 0, 320, 100), its torn edge (rows 99..
 *     109, index 0 transparent) and the box, at DOS's places from the DOS map view's origin (D6fSd's
 *     pdos_r_dos_place, B 11.3's clamp; without a map window B16's anchor, the Windows window's top-left), the
 *     Windows newspaper window hidden by a cover from its show (D6fS-a's covers, pdos_reskin.h) so the play screen
 *     shows beneath as in DOS; over an N scene the same drawing on page 0, saved before and restored after (DOS's
 *     G#20 save and restore, O21:0070, 0417), rows 101 and 25 ready meanwhile;
 *   - row 119 (ShowNewspaper(-2) from AnnounceGovernmentChange): an N frame: page 0 saved, the play palette, the
 *     newspaper(-2) and New Cabinet with the GOVT portraits of the government now (pdos_report_portraits, O5:1AF6),
 *     page 0 restored at the end (R:0ADE:03BF);
 *   - rows 23 and 24 (CompleteResearch's dialog 146 / 147, GR_DialogOpen at 1170:246D): an N frame from the
 *     dialog's open: the picture, DOS's sentence (the core's names; else the core's text by D6fSc's line rule), the
 *     cell of the core's research target, the fade on the timeline; CompleteResearch's newspaper instead of the
 *     pictures (1170:269B) takes DOS's sentence as its headline (R:0ADE:1584 builds DGROUP:BA06 for both branches);
 *   - row 26 (AskCivilizationQuizQuestion's dialog 149): an N frame from the dialog's open: each part at the core's
 *     call that draws its counterpart; the answers are the core's MenuZ box (D5b's R box on the N canvas; the MenuZ
 *     runs in the quiz's own dialog) at DOS's place without the core's header lines (pdos_reskin_rows_only: DOS draws
 *     the question as screen text), kept drawn after the answer as DOS's page 0 keeps it;
 *   - input (pdos_adapt.c): I-wait (any key, a left press at class X, the scene's window) while an N scene of this
 *     module waits (pdos_news_waits), the re-skinned box's I-menu while the quiz's answers run, the A view's I-pass
 *     over the A frame (the core's WaitForKeyOrClick ends at any key or left press);
 *   - each scene's window is claimed (logical) and everything the core draws on it is absorbed; the bitmaps made
 *     while it runs are declined (no shadow): page 0 holds DOS's screen; the window's destruction ends the scene
 *     (the quiz's exit kind R:0238:1B44, O16:0021; the others none: O21:0417, R:0ADE:03BF restore the screen; the
 *     discovery's R:0238:1B44 comes after the research choice, R:0ADE:1CB5).
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory only; the
 * torn edge's numbers from pdos_rand, never the core's (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_NEWS_H
#define PDOS_SCN_NEWS_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"
#include "pdos_rand.h"
#include "pdos_shapes.h"

struct ObsEvent;
struct ObsProbe;
struct PdosLogStep;
struct PdosShadow;
struct PdosShadowRes;

#define PDOS_NEWS_STRIP_ID 0xFF40u   /* the A elements (private ids outside the handles, as PDOS_R_COVER_ID) */
#define PDOS_NEWS_EDGE_ID 0xFF41u
#define PDOS_NEWS_BOX_ID 0xFF42u
#define PDOS_NEWS_TEXT 1024          /* DGROUP:BA06's text */
#define PDOS_NEWS_LINE 128           /* one line of the masthead, tag, price, date, slogan */
#define PDOS_NEWS_W 320
#define PDOS_NEWS_H 100              /* O21:008C: (0, 0, 320, 100) */
#define PDOS_NEWS_EDGE_Y 99          /* the torn edge's first row: 100 - random(2) */
#define PDOS_NEWS_EDGE_H 11          /* rows 99..109: the shape is 9 rows high (SPRITES 6.5) */
#define PDOS_NEWS_EDGES 16           /* O21:0179: k < 10h */
#define PDOS_NEWS_EDGE_DX 20         /* O21:0163: 14h k */
#define PDOS_NEWS_EDGE_DX98 40       /* OPT-GFX-PC98-06: OVL21 1000:017C, 28h k PC-98 pixels */
#define PDOS_NEWS_EDGE_Y98 200       /* OVL21 1000:0169: C8h - random(2), PC-98 pixels */
#define PDOS_NEWS_BOX_X 80           /* O21:03EF: R:1D05:0018(5181, 50h, 80h) */
#define PDOS_NEWS_BOX_Y 128
#define PDOS_NEWS_NARROW 200         /* O21:022C: the ornaments below a width of C8h */
#define PDOS_NEWS_ORN_X1 8           /* O21:023A */
#define PDOS_NEWS_ORN_X2 268         /* O21:0251: 10Ch */
#define PDOS_DISC_STEPS 30           /* R:0ADE:1984: R:0000:04AA(1Eh, C5BE), 180 frames */
#define PDOS_DISC_X 96               /* R:0ADE:187E */
#define PDOS_DISC_CX 174             /* R:0ADE:18EC: AEh */
#define PDOS_QUIZ_BG 0xFDu           /* O16:00E3: [bp-2] = 0FDh with DGROUP:D762 set */
#define PDOS_QUIZ_BG_EGA 0x0Fu       /* O16:00E1: 0Fh on EGA (OPT-GFX-EGA-05) */

/* ---- the newspaper (pure) ---------------------------------------------------------------------------------------- */
typedef struct PdosNews {
    uint8_t cabinet;                          /* the mode -2 (no torn edge, no box) */
    uint8_t headline[PDOS_NEWS_TEXT];         /* DOS bytes, line feeds kept (folded from the core's text) */
    uint8_t name[PDOS_NEWS_LINE];             /* the masthead */
    uint8_t tag[PDOS_NEWS_LINE];
    uint8_t price[PDOS_NEWS_LINE];
    uint8_t date[PDOS_NEWS_LINE];
    uint8_t slogan[PDOS_NEWS_TEXT];           /* one line (DOS's section is one record) */
    uint8_t orn[2][8];                        /* DGROUP:5147, 514B; empty: none drawn */
} PdosNews;
/* O21:0078..03DC on p (DOS coordinates (0, 0) at the strip's top-left; p's surface takes rows 0..109): returns the
 * masthead's width in font 5 (the ornaments' test).  edge NULL: no torn edge; r the edge's generator (NULL: none).
 * OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.9): on a port of k 2 the PC-98 program's OVL21 1000:0000: the
 * strip's fills and one-pixel lines at PC-98 pixels in BASE.PIC's colours (PDOS_P98_MAP_DAC + 0 and + 15), the text
 * at DOS's places doubled, the ornaments below a width of C8h PC-98 pixels */
int16_t pdos_news_draw(PdosPort *p, const PdosNews *n, const PdosShape *edge, PdosRand *r);
/* the torn edge alone (O21:014D..017D) on p: the shape at (20 k, 100 - random(2) + dy) for k 0..15; on a port of k
 * 2 at PC-98 pixel (40 k, 200 - random(2) + 2 dy) (OVL21 1000:0159..0183) */
void pdos_news_edge(PdosPort *p, const PdosShape *edge, PdosRand *r, int16_t dy);
/* R:1D05:0018(text, x, y) drawn on p through a view of m (the art pages, DGROUP:2F98 = textured): the box's
 * layout; the text's lines are split at its line feeds */
struct PdosMenuBox;
int pdos_news_box(const PdosMach *m, PdosPort *p, const uint8_t *text, int font, int16_t x, int16_t y, int textured,
                  struct PdosMenuBox *out);
/* the cabinet's bottom half (O5:1C38..1D01) on page 0 of m from the portraits of art's page 2; titles[i] DOS bytes
 * (the last character dropped here, O5:1CE6) */
void pdos_news_cabinet(PdosMach *m, PdosMach *art, const uint8_t *title, const uint8_t titles[4][40]);
/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.14): on the PC-98 driver's machine (m->p98) the portraits are the
 * PC-98's advisors, BASE2 PDOS_NEWS_CABINET98_SPRITE + n (+ 4 with advance 14h, pdos_report_modern), 44 x 44 PC-98
 * pixels centred in DOS's cells (20 + 80 n, 118, 40 x 60); DOS's page-2 portrait where the sprite is missing */
#define PDOS_NEWS_CABINET98_SPRITE 181
/* OPT-GFX-PC98-06 (4.15): the quiz on the PC-98 driver (OVL16 1000:0036): the ground 0 ([C330]), ICONPG1.PIC's
 * palette (1000:00F0), the title in 12 ([7BE2]), the question in 4, its lines in 12, the pages in 15 ([BBF0]), CORRECT
 * in 10 ([9CF2]), INCORRECT in 12, the answers at x F0h PC-98 pixels in the quiz's words (PDOS_P98W_QUIZ) */
#define PDOS_QUIZ_BG98 0u
#define PDOS_QUIZ_MENU_X98 120       /* DOS units: OVL16 1000:04E8, 0500 (F0h PC-98 pixels; DOS's 64h) */
/* the colour words for an anchored box now: PDOS_P98W_QUIZ while the PC-98 quiz's answers run, else 0 */
int pdos_news_words98(void);

/* ---- the discovery and the quiz (pure) ------------------------------------------------------------------------- */
/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.16): pdos_news_disc_page on the PC-98 driver's machine (m->p98)
 * draws the PC-98's pictures of the same names (pdos_p98_pic_for): the screen black (root 1825:191A), DISCOVR<n>.PIC
 * with its palette at once (1825:192B..194B), the text box as on DOS (1825:1A4E: DOS's place doubled), the cell cut
 * from the PC-98's ICONPG<n>.PIC at DOS's rectangle doubled (1825:1AF9..1B2B) to DOS's place doubled (DISCOVR1:
 * (238, 124); DISCOVR2: (238, 106), where the PC-98 draws it at 60h and copies 6Ah's rows over it); DISCOVR2's text in
 * PDOS_P98W_DISC2's 11 (port choice: the words' 0 is the board's white); DOS's pictures where the PC-98 has none */
/* O8:16C4: the first cell of tab (n bytes, sign-extended) equal to adv, -1 none (D7h's pdos_pedia_cell rule) */
int pdos_news_cell(const uint8_t *tab, uint32_t n, int adv);
/* the advance cell's file (PDOS_F_ICONPG1_PIC + cell / 9) and its source and destination through O8:16F7 (clipped to
 * 319 x 199, narrowed at the left edge) centred at (cx, cy): 1, or 0 for no cell */
typedef struct PdosNewsCell {
    int file;
    int16_t sx, sy, w, h, dx, dy;
} PdosNewsCell;
int pdos_news_cell_rect(int cell, int16_t cx, int16_t cy, PdosNewsCell *c);
/* the cell copied opaque from pic to p (G#20).  OPT-GFX-EGA-05: on an EGA page the picture's pixels as its load left
 * them on page 1 at (0, 0), through its E0 table */
void pdos_news_cell_draw(PdosPort *p, const PdosPic *pic, const PdosNewsCell *c);
/* the DOS sentence of R:0ADE:178C..1849 from the DOS words (w[0] " scientists", w[1] " wise men", w[2] the middle, w[4]
 * the end) and the core's names: adj, the advance; out the text (lines split at its line feeds) */
size_t pdos_news_disc_text(const uint8_t *adj, int wise, const uint8_t *advance, const uint8_t *const w[5],
                           uint8_t *out, size_t cap);
/* the discovery's page 0 (R:0ADE:1738..1931) on m: the picture, its palette in m's DAC, the text box, the cell; 1.
 * OPT-GFX-EGA-05: on EGA the picture through its E0 table and the DAC unchanged (EGRAPHIC takes no M0) */
int pdos_news_disc_page(PdosMach *m, const PdosPic *disc, int two, const uint8_t *text, const PdosPic *cellpic,
                        const PdosNewsCell *c);

/* ---- the queries, injectable for tests ------------------------------------------------------------------------- */
typedef struct PdosNewsQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);                         /* emulated memory */
    const PdosPic *(*pic)(int file);                                                 /* a DOS picture */
    const uint8_t *(*tab)(int table, uint32_t *len);                                 /* pdos_table */
    const uint8_t *(*str)(int table, uint32_t i, uint32_t *len);                     /* pdos_table_str */
    int (*section)(int file, const char *name, const uint8_t **text, uint32_t *len);   /* pdos_text_section */
    const PdosShape *(*shape)(int family, int index);                                /* pdos_shape */
} PdosNewsQ;
void pdos_news_set_query(const PdosNewsQ *q);   /* NULL: the default; members left NULL keep theirs */

/* ---- the run (pdos_profile.c) ---------------------------------------------------------------------------------- */
void pdos_news_reset(void);
void pdos_news_on_event(const struct ObsEvent *e);      /* before the shadow engine's */
void pdos_news_on_probe(const struct ObsProbe *p);      /* entries and exits */
void pdos_news_present(void);                           /* every core present: the A elements placed */
/* DEF-1: the A newspaper's rectangles while its elements are set (A canvas pixels: the strip with its torn edge, then
 * the box), at most max: the count.  pdos_reskin_a_rects reports them with the re-skins, so the windowless canvas
 * shows them whole as floats (wl.h) and the zoom layer stays beneath them */
int pdos_news_a_rects(PresentRect *out, int max);
/* tests (observer builds; else nothing): the drawn A newspaper's elements placed with DOS's (0, 0) at canvas
 * (ox, oy), as pdos_news_present places them from the map window */
void pdos_news_test_place(int32_t ox, int32_t oy);
void pdos_news_advance(uint64_t now_us);                /* every tick: the discovery's fade (TX) */
enum { PDOS_NEWS_K_NONE = 0, PDOS_NEWS_K_NEWS, PDOS_NEWS_K_CABINET, PDOS_NEWS_K_DISC, PDOS_NEWS_K_QUIZ };
int pdos_news_kind(void);                               /* the scene running now */
int pdos_news_on_a(void);                               /* 1: the newspaper on the A canvas */
int pdos_news_pointer_hidden(void);
/* pdos_adapt's frame-1 scene (I-wait, class X): 1 while an N scene of this module waits for a key or a press (the
 * discovery, New Cabinet, the newspaper over an N scene, the quiz but while its answers run: those are the re-skinned
 * box's, I-menu), its window pdos_news_wnd() (the dialog of the scene; 0 for none) */
int pdos_news_waits(void);
uint16_t pdos_news_wnd(void);
/* the shadow owner "report" asks (pdos_scn_report.c): 1 with res for the scene's window (logical), -1 for a bitmap
 * made while the scene runs (declined), 0 not this module's */
int pdos_news_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set,
                    struct PdosShadowRes *res, void **sctx);
int pdos_news_owns(struct PdosShadow *s);
void pdos_news_absorb(void);
/* the step log (pdos_seq.c's timeline.log sink): "news" (arg the row; dos O21:0000 / O5:1BA2 / R:0ADE:1584 /
 * O16:002C), "news_end" (arg the exit kind), the discovery's "fade" (R:0ADE:198C, 30) and "disc_faded" */
void pdos_news_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);

typedef struct PdosNewsDiag {
    uint32_t news;                   /* newspapers drawn (row 101) */
    uint32_t news_a;                 /* of them on the A canvas */
    uint32_t cabinets;               /* New Cabinet screens (row 119) */
    uint32_t cabinet98_portraits;    /* OPT-GFX-PC98-06: the cabinet's portraits drawn as the PC-98's BASE2 sprites */
    uint32_t discs;                  /* discoveries (rows 23, 24) */
    uint32_t disc_fades;             /* their fades ended */
    uint32_t disc_ega;               /* of them on EGA: no palette, no fade (OPT-GFX-EGA-05) */
    uint32_t quizzes;                /* quiz questions (row 26) */
    uint32_t quiz_texts;             /* KING sections drawn (QUIZ, QUIZ2, CORRECT, INCORRECT) */
    uint32_t dos_texts;              /* KING sections drawn as DOS's (the slogans and the quiz's) */
    uint32_t core_texts;             /* the core's text kept (no DOS section, no DOS words) */
    uint32_t cells;                  /* ICONPG cells drawn */
    uint32_t cell_none;              /* no cell (a lookup of -1, no picture) */
    uint32_t pic_missing;
    uint32_t ends;
    uint32_t absorbed;               /* the core's drawing on the scenes' windows */
    uint32_t declined;               /* bitmaps declined while a scene runs */
    uint32_t unread;
} PdosNewsDiag;
const PdosNewsDiag *pdos_news_diag(void);
/* "news news .. news_a .. cabinets .. cabinet98_portraits .. discs .. disc_fades .. disc_ega .. quizzes .. quiz_texts
 * .. dos_texts .. core_texts .. cells .. cell_none .. pic_missing .. ends .. absorbed .. declined .. unread .." */
const char *pdos_news_diag_line(void);

#endif /* PDOS_SCN_NEWS_H */
