/*
 * pdos_scn_report.h - the N scenes in play over A and the O14 report frame (extension D7a; docs/verify/BRIEF-d7.md
 * unit D7a, decisions 3, 6, 10; design docs/verify/ext-d1-draft-B.md 6.3, 9.2, 7.5, 8.1..8.5, 10.1; draft C C.9;
 * docs/dos/SCENES-PLAY.md 7.14; DOS-PROFILE.md rows 25, 67, 98, 2.4 F18, 1.7.2 I-report).
 *
 * The report renderer.  A report row of its table (D7a: row 67, Advisors > City Status, ShowCityStatus 1018:208F;
 * the DOS routine O14:186F) is shown as the DOS O14 frame on the N canvas while the core draws its Windows report:
 *   - at OpenReportScreenWithHeader 1018:0000's entry inside such a report the N machine takes the play palette
 *     (PDOS_PAL_KEEP in play: the O14 reports change no DAC entry), page 0 is filled with the report's background
 *     (O14:001C: R:0000:0BFA(0, 0, 320, 200, background) on the screen port), and the opener's row, the frame's row 98
 *     and the picture dialog's row 25 are ready (pdos_scene_set_ready): the N frame shows from there (B 6.3);
 *   - the report window (dialog 148 of GR_DialogOpen's call 1018:0053) and the report port's bitmap (GR_PortOpen's call
 *     1018:0108, g_reportPort 1238:0000 +1Ah) are claimed by the shadow owner "report" (B 7.5) at the logical
 *     resolution.  The core's GDI fills of both (OpenReportScreenWithHeader's FillRect of the window, DrawReportHeader
 *     1018:015D's of the port) fill them with the DOS background; the replay (D6b) draws the core's texts into the
 *     port's shadow in DOS fonts and colours; a copy of the port to the window (CopyPortToWindow 10D0:0854 at each page
 *     end and in CloseReportScreen 1018:0380) copies the port's shadow to the window's and to page 0: the DOS screen
 *     shows each page as the core's window does;
 *   - the title (DrawReportHeader's DrawCenteredShadowedScreenText, call 1018:022F, Windows font 7 shadowed): DOS
 *     draws it with R:0182:00B3 centred at (160, 2) in colour 15, in the font in effect (1; 2.4 F18, OB4 on these
 *     paths), without a shadow (O14:003A..004E).  After the replay drew it (shadowed, font 1 by F18's row) its rows are
 *     filled with the background again and it is drawn unshadowed.  The realm line (160, 10) and the leader and year
 *     line (160, 18) are the core's texts (the DOS words are the same: O14:0070..0131 against 1018:0247..035F) drawn by
 *     the replay;
 *   - City Status (O14:186F): rows from y 32, 8 apart, 20 a page, as the core's (1018:20B6..24B5).  DOS draws the
 *     production column at x 172 as one string in colour 15 (the name, then " (stored/cost)", O14's BA06), the core
 *     the name with DrawScreenText and the rest with DrawTextAtPen 10D8:002D in grey (7) at its pen: the pen text is
 *     drawn at x 172 + the DOS width of the name as the replay drew it (folded; an improvement truncated to 96 by
 *     R:1F4D:04F7's rule from TruncateStringToLogicalWidth's original), in colour 15; with no production name (a
 *     production of 40h or more) the core's pen text is the stats line again and DOS draws BA06 (that line) at 172;
 *   - ShowCityStatus's ProcessCity(city, -1) (call 1018:2148: a computation, no screen; DOS R:0D12:0045) pushes row 97
 *     above the report: its readiness is held while it runs, so the frame never turns to A inside it;
 *   - the pointer is hidden while the report shows (O14:0000: R:01A8:0268; O14:013B: R:01A8:0250);
 *   - the end: the report window's destruction (GR_DialogClose 1098:1612 destroys it before RestoreMapAfterDialog):
 *     the rows are no longer ready (the A frame), and the report's exit kind is named for the return trigger
 *     (pdos_fx.h; City Status: none, O14:013B restores the screen with R:0866:25D7).
 * Reports outside the table are not touched: their rows stay not ready (the A frame), as before D7a.
 *
 * Extension D7b (BRIEF-d7 unit D7b; DOS-PROFILE rows 68..72; SCENES-PLAY 7.14): the advisors' reports join the table:
 * Military O14:03AD and Losses O14:061F (row 68; DrawCasualtyReport's page in background 4), Intelligence O14:0D43 (row
 * 69, DOS background 1 where the core passes 0) with its dossier O14:1164, Attitude O14:15F4 (row 70), Trade O14:07F1
 * (row 71), Science O14:014B (row 72).  Their bodies are the core's primitives drawn by the replay; where the O14
 * listing draws a primitive elsewhere, in another colour or as one string with the core's pen texts (DrawTextAtPen),
 * the replay's place hook (pdos_replay_set_place) changes it by the call site, each with its listing address in the
 * site table of pdos_scn_report.c.  DrawAdvisorPortrait 1018:24C5's sunken panel has no DOS form (its events dropped);
 * its DrawTile is the DOS portrait G#20 from page 2 (160 + 40n, 140, 40, 60) to (278, 2).  The bitmaps a DrawTile of
 * the report makes (its buffer, 11A8:12D5, composed as raw bits; or its image and mask) are declined by the report's
 * claim (pdos_shadow.h: no shadow, their bits not followed); their copy to the port is dropped, the DOS shape drawn at
 * the DrawTile's entry.  The Attitude citizens (DrawCityPeopleRow's DrawTiles) are drawn as R:0D12:6ED4 places them
 * (the core's sequence, DOS pitches and gaps, the first g_unhappyOverflow unhappy ones recoloured 5 -> 12).
 * DrawBeveledLabelBox 1030:8C11 (the INFO buttons) is R:0D12:71BF's transcription: only its colours change, to the DOS
 * civilization colour.  The dossier's report window (ShowNestedCivDossier 1018:176C) nests over the report's: its
 * destruction restores the report's window and port, and the report then ends with the exit kind R:0238:1B44 (O14:110A,
 * 1147..114D).  During Intelligence's wait for INFO the DOS pointer is shown (O14:1079) and the I-report/info rows
 * apply (class P).
 *
 * Extension D7c (BRIEF-d7 unit D7c; DOS-PROFILE rows 73..77, 123; SCENES-PLAY 7.14, 7.15; pdos_scn_world.h): the World
 * reports and the historian join the table, each with its DOS background (Top 5 3 and Demographics 1 where the core
 * passes 0) and its end (the Score R:0238:1B44, O20:13EB; the others none).  OpenBlankReportScreen 1188:0000's
 * background is its only argument.  Placed by the call site: Wonders' title R:0182:0086 at (64h, 0Ch) not centred,
 * its frames R:1D05:0A05(8, y, 12Fh, 0Fh) in the owner's DOS colour and its icons 2 lower; Top 5's title at (50h, 0Ch),
 * its row names in the owner's colour (drawn when the row's city is known, at its ProcessCity), its citizens as
 * R:0D12:6ED4(city, 30h, y + 0Ah, specialists, A0h) places them, its wonder icons left to right from
 * 30h + clamp(8 size, 0, A0h) + 8 (none from x 125h) and its frames (8, y, 12Fh, 19h); the Score's lines below the
 * citizens 2 (the achievements and its wonder rows) and 4 (the lines after them) higher, its wonder icons on DOS's
 * line and its wonder names at x + 14h in colour 11; Demographics' best civilization ending at 13Eh by the DOS width in
 * the DOS colour; the historian's frames (8, y, 12Fh, 0Fh) and its mini palace R:0238:14A3 at (80h, y - 0Dh) with the
 * core's slot tiles (its ground line and the core's tiles dropped).  The World Map is drawn whole in its DOS form
 * (4 x 4 page-2 tiles over the whole screen, cities and units in the civilization colours) into the report window's
 * shadow after the window's fill, from the core's state; the core's map drawing, its strip copies and the closing copy
 * are dropped.  Wonders with no wonder built is quiet: DOS draws nothing and waits over the play screen (O12:080D), so
 * no N frame is shown (the A frame stays), its surfaces' events are dropped, the pointer is hidden and the I-report
 * rows apply.  The core's ProcessCity(city, -1) inside these reports holds row 97 as City Status's does.
 *
 * The advisor portraits (SPRITES 7, O5:1AF6, CORRESPONDENCE 3): the four GOVT portraits of the human player's
 * government at page 2 (160 + 40n, 140, 40 x 60) of the A machine (the page pdos_prov's PAGE2 counterparts are drawn
 * from), the picture govt<d><a|m>.pic (0, 0, 160 x 60) chosen by GetCourtStyle 1160:3487's rule from the core's state
 * read at use (each report's opener); pdos_prov's T1 rule (advisor n of g_advisorShapes <-> page 2 n, header 3 + n).
 * The report window's copy (on_copy) accepts any logical source shadow, so a report port whose bitmap had a shadow
 * before the report (not claimed by this owner) still reaches page 0.
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory only; no
 * random number (P0).  Portable C (DESIGN.md 1).
 *
 * Extension D7n (BRIEF-d7 unit D7n; DOS-PROFILE row 114, T6, P12, P37, E17, E23; SCENES-PLAY 7.17; pdos_scn_end.h): the
 * conqueror ending ShowConquerorEnding 1180:152F (DOS O9:0DDE) joins the table (background 0, the end R:0238:1B44).
 * Its view begins at its dialog 148's GR_DialogOpen (1180:1546) as the rating's; everything on its window and port is
 * dropped and the bitmaps made while it shows are declined (no shadow).  Each ShowConqueredCivLeader 1180:17E9 entry
 * (PlayReplay's mode 4) runs the conquered leader O9:0F79 on a TX timeline (pdos_tl.h, sequence PDOS_SEQ_FX_FADE):
 * the fade to black (5 steps, 30 frames), SLAM1 with the trophies, the KING head and upper mouth, the fade-in to
 * SLAM1.PAL with KING's 64..143 (8 steps, 48 frames), the trophy's place, then at the core's pace (TC) the lines, the
 * strip and the lower mouth at the core's caption strip (1180:1EB6) and the dissolve (G#10(1, 1Eh)) at its whole
 * background (1180:1FA0); the final caption strip (1180:175F) draws the panel and the two lines in font 6.  The
 * leader's portrait p is DOS's LEADER_PORTRAIT[g_playerCivId[victim]] (compared with the core's
 * g_tribePortraitIndices), the mouths' place LEADER_FACE_X / _Y's (D7k's tables: [DGROUP:642E] and [6430] hold the
 * segment of [640A], OFFSETS.md); the trophies' places are DOS's (O9:1254..1299; compared at the end with the
 * core's g_conquestTrophyCount and the places it took).  Steps: "conq_leader" (arg p), "conq_head" (the trophies
 * shown), "conq_trophy" (its place), "conq_text", "conq_dissolve", "conq_shown" on the timeline, "conq_final" (arg
 * the trophies) a probe step.  pdos_report_advance runs the timeline at every presentation tick.
 */
#ifndef PDOS_SCN_REPORT_H
#define PDOS_SCN_REPORT_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"

struct ObsEvent;
struct ObsProbe;
struct PdosLogStep;

/* ---- the queries, injectable for tests ------------------------------------------------------------------------- */
typedef struct PdosReportQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);     /* emulated memory: the bytes copied */
    int (*font)(uint32_t ra);         /* the DOS font of logical text at a call site (pdos_fontmap_logical), 0 none */
    const PdosPic *(*pic)(int file);  /* a DOS picture of the store (pdos_pic), NULL none */
    uint16_t (*u16)(int table, uint32_t i);   /* extension D7b: a registry table's word (pdos_table_u16), 0 none */
} PdosReportQ;
void pdos_report_set_query(const PdosReportQ *q);   /* NULL: the default; members left NULL keep theirs */

/* ---- the run (pdos_profile.c) ---------------------------------------------------------------------------------- */
/* forgets the open report and the counters; registers the shadow owner "report" and pdos_prov's T1 rule */
void pdos_report_reset(void);
/* before the shadow engine's (the report window's creation and destruction) */
void pdos_report_on_event(const struct ObsEvent *e);
/* entries after the shadow engine's and the provenance's (draft B 2.1 step 6); exits after the replay's (step 3: the
 * title drawn by the replay's leave is drawn again unshadowed) */
void pdos_report_on_probe(const struct ObsProbe *p);
/* 1 while a report of the table shows on page 0 (its rows ready) */
int pdos_report_shown(void);
/* extension D7c: 1 while a report of the table runs, shown or quiet (Wonders with no wonder: no N frame) */
int pdos_report_active(void);
/* the report window while it runs (extension D7c: also quiet), 0 none (the I-report rows' class X window,
 * pdos_adapt.c) */
uint16_t pdos_report_wnd(void);
/* 1 while the DOS pointer is hidden by a report (R:01A8:0268 .. R:01A8:0250); extension D7b: not in
 * Intelligence's wait for INFO, where O14:1079 shows it; extension D7c: also in a quiet report (O12:0813) */
int pdos_report_pointer_hidden(void);
/* extension D7b: 1 while Intelligence's wait for INFO runs (from ShowIntelligenceAdvisor's PollMouseClick 1108:0000
 * at 1018:1641 to its CloseReportScreen or the dossier's opener; DOS O14:1079..10B8): the I-report/info rows'
 * scene (pdos_adapt.c) */
int pdos_report_info_wait(void);
/* the step log (the sequencer's timeline.log sink, pdos_seq.c): "report" (arg the opener's row; dos the report's
 * routine), "report_copy" (arg the copies so far: each page shown), "report_end" (arg the exit kind; dos O14:013B) */
void pdos_report_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);
/* extension D7n: every presentation tick (the profile's advance, visible or not): the conquered leader's timeline
 * runs to now_us */
void pdos_report_advance(uint64_t now_us);
/* extension D7n: a registry byte table's entry (LEADER_PORTRAIT; pdos_table_u8, 0 none) for tests; NULL: the default */
void pdos_report_set_u8(uint8_t (*u8)(int table, uint32_t i));

typedef struct PdosReportDiag {
    uint32_t opens;                   /* reports of the table shown */
    uint32_t ends;                    /* their windows destroyed */
    uint32_t fills_window;            /* the core's fills of the report window, drawn in the DOS background */
    uint32_t fills_port;              /* its fills of the report port */
    uint32_t titles;                  /* titles drawn again without the shadow */
    uint32_t pens;                    /* pen texts drawn in the production column */
    uint32_t copies;                  /* port-to-window copies shown on page 0 */
    uint32_t city_holds;              /* ProcessCity(city, -1) calls with row 97 held */
    uint32_t portraits;               /* GOVT pictures loaded into page 2 */
    uint32_t portrait_none;           /* no GOVT picture: unreadable state or no such file (govt3m) */
    uint32_t other;                   /* events on the report's surfaces left to the engine (unexplained) */
    /* extension D7b */
    uint32_t placed;                  /* replayed primitives moved, recoloured or drawn by their DOS site */
    uint32_t drawn_portraits;         /* advisor portraits drawn at (278, 2) */
    uint32_t citizens;                /* Attitude citizens drawn at their DOS place */
    uint32_t labels;                  /* INFO buttons drawn as R:0D12:71BF */
    uint32_t dropped;                 /* events of DrawAdvisorPortrait's panel and DrawTile's copies dropped */
    uint32_t nests;                   /* dossiers opened over the Intelligence report */
    uint32_t info_waits;              /* Intelligence's INFO waits begun */
    uint32_t tile_unknown;            /* DrawTiles on the report port with no DOS form (dropped) */
    /* extension D7c */
    uint32_t quiets;                  /* Wonders opened with no wonder built (no N frame) */
    uint32_t world_maps;              /* World Maps drawn in the DOS form */
    uint32_t world_squares;           /* their squares drawn */
    uint32_t world_unread;            /* World Maps not drawn: the core's state unreadable */
    uint32_t palaces;                 /* historian mini palaces drawn at (80h, y - 0Dh) */
    uint32_t names;                   /* Top 5 row names drawn in their owner's colour */
    /* extension D7m */
    uint32_t graphs;                  /* power graphs' polylines drawn (O12:0733) */
    uint32_t graph_segments;          /* their segments */
    uint32_t ratings;                 /* rating screens drawn (O3:065D) */
    uint32_t replays;                 /* replay maps drawn (O9:0113) */
    uint32_t replay_lines;            /* replay event bars drawn (O9:08A3) */
    uint32_t replay_regions;          /* replay territories drawn (O9:0AC8) */
    uint32_t replay_squares;          /* their squares */
    uint32_t menu_same;               /* replay questions whose words are DOS's (DGROUP:3FB0) */
    uint32_t menu_differs;            /* replay questions whose words are not (or no DOS data) */
    uint32_t fame_palettes;           /* the play palette taken for the Hall of Fame after the game (L26) */
    uint32_t end_unread;              /* D7m drawings not made or made without texts: the core's state unreadable */
    /* extension D7n */
    uint32_t conquests;               /* conqueror endings shown (O9:0DDE) */
    uint32_t conq_leaders;            /* conquered leaders started (O9:0F79) */
    uint32_t conq_trophies;           /* trophies placed (O9:1254..1299) */
    uint32_t conq_texts;              /* the leaders' lines drawn at the core's caption strip */
    uint32_t conq_dissolves;          /* the dissolves started at the core's whole background */
    uint32_t conq_finals;             /* the final panel and lines drawn (O9:0E5B..0F32) */
    uint32_t conq_portrait_differs;   /* DOS's LEADER_PORTRAIT not the core's g_tribePortraitIndices (or unread) */
    uint32_t conq_trophy_differs;     /* at the end: the trophy count or the places taken not the core's */
    uint32_t conq_pic_missing;        /* a leader not drawn: a picture missing in the store */
    uint32_t conq_unread;             /* a leader not drawn: the core's state unreadable or no KING file */
} PdosReportDiag;
const PdosReportDiag *pdos_report_diag(void);
/* "report opens .. ends .. ... return_none .. return_1b44 .. return_1beb .. fade_ended .. fade_abandoned .. placed ..
 * drawn_portraits .. citizens .. labels .. dropped .. nests .. info_waits .. tile_unknown .. quiets .. world_maps ..
 * world_squares .. world_unread .. palaces .. names .. graphs .. graph_segments .. ratings .. replays ..
 * replay_lines .. replay_regions .. replay_squares .. menu_same .. menu_differs .. fame_palettes .. end_unread ..
 * conquests .. conq_leaders .. conq_trophies .. conq_texts .. conq_dissolves .. conq_finals .. conq_portrait_differs ..
 * conq_trophy_differs .. conq_pic_missing .. conq_unread .." (extension D7n: the last ten) */
const char *pdos_report_diag_line(void);

/* ---- the advisor portraits (pure parts first) ------------------------------------------------------------------ */
/* GetCourtStyle 1160:3487's rule on the DOS file (O5:1B0F..1B58): d = 3 for government 3 (no modern variant), else
 * government / 2 (toward 0); 'm' when modern.  PDOS_F_GOVT<d><a|m>_PIC, or -1 (govt3m and d outside 0..3: no file) */
int pdos_report_govt_file(int government, int modern);
/* O5:1B68..1B84: the picture's (0, 0, 160 x 60) to page 2 (160, 140) of m (G#20); 0 when the picture is smaller.
 * On EGA through the picture's E0 table (OPT-GFX-EGA-05) */
int pdos_report_portraits_load(PdosMach *m, const PdosPic *govt);
/* at use (every report's opener, OpenReportScreenWithHeader or OpenBlankReportScreen): the human player's government
 * and advance 14h (PlayerKnowsAdvance: never for player 0) read now, page 2 of pdos_ma loaded.  1 with the portraits
 * there; 0 (counted portrait_none) when the state is unreadable or the picture missing (govt3m) */
int pdos_report_portraits(void);
/* OPT-GFX-PC98-05: the human player's advance 14h known now (PlayerKnowsAdvance: never for player 0), the PC-98's
 * portrait set (OVL07 21CA: BASE2 185..188, else 181..184); 0 when the state is unreadable */
int pdos_report_modern(void);
/* the portrait of advisor n (0 Defense, 1 Domestic, 2 Foreign, 3 Science) from page 2 of m to (x, y) of dst: G#20
 * (160 + 40n, 140, 40, 60) as O14:0206..0226 copies it to (278, 2); nothing for n outside 0..3 */
void pdos_report_portrait(PdosMach *m, int n, PdosPort *dst, int16_t x, int16_t y);

#endif /* PDOS_SCN_REPORT_H */
