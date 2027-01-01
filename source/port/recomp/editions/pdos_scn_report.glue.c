/*
 * pdos_scn_report.glue.c - the N scenes in play over A and the O14 report frame (pdos_scn_report.h; extension D7a);
 * the advisors' reports (extension D7b); the World reports and the historian (extension D7c); the end of the game: the
 * power graph, the replay and the rating (extension D7m); the conqueror ending (extension D7n).  Portable C.
 *
 * This is civ64's own part: which of the core's calls belongs to which place of a report, the sessions, the shadows and
 * the logs.  The numbers by which DOS's reports differ from the core's (IM_...), the pitch of a row of citizens, the
 * colours of a label, the PC-98's shadowed text, the steps of a conquered leader and the style of a government come from
 * the builder's editions (recomp/editions16.py; pdos_scn_report.spec.py names the addresses).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_fontmap.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_p98st.h"                     /* OPT-GFX-PC98-06: SLAM1.PIC, SLAM2.SPC, the fades */
#include "pdos_pal.h"
#include "pdos_prov.h"
#include "pdos_registry.h"
#include "pdos_replay.h"
#include "pdos_scene.h"
#include "pdos_rand.h"                      /* extension D7m */
#include "pdos_scn_end.h"                   /* extension D7m */
#include "pdos_scn_leader.h"                /* extension D7n: the KING files and the mouths' place */
#include "pdos_scn_news.h"                    /* extension D7i: its window and bitmaps through this owner */
#include "pdos_scn_report.h"
#include "pdos_scn_world.h"                 /* extension D7c */
#include "pdos_shadow.h"
#include "pdos_shapes98.h"                  /* OPT-GFX-PC98-05 */
#include "pdos_tl.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_own.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)
static int rc_row(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_leader(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_WIN)
static int rc_style(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
static const uint8_t g_map98[16] = {0u};
static const uint8_t g_field98[1] = {0u};
static int rc_shadow98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_leader98(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef _MSC_VER
#pragma optimize("", off)               /* cl /O2 is slow on the large generated functions */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif
/* a gap between two groups of citizens, the core's turned into DOS's (without an edition: none) */
#define ROW_GAP(e) (IM_ROW_GAP_WIN != 0 ? (e) * IM_ROW_GAP / IM_ROW_GAP_WIN : 0)

/* the scene rows (DOS-PROFILE.md 1.2..1.5) */
#define ROW_PICTURE 25u                     /* dialog 148 (the report window's opener of WI 4.2) */
#define ROW_FRAME 98u                       /* Advisors and reports: the O14 frame and its close */
#define ROW_CITY 97u                        /* the city screen (ProcessCity 1030:0000) */

/* the call sites (return addresses) of the core's report functions (core/seg003_1010.c, seg004_1018_r.c) */
#define RA_OPEN_DLG 0x10180058u             /* GR_DialogOpen(148, ...) in OpenReportScreenWithHeader, 1018:0053 */
#define RA_OPEN_PORT 0x1018010Du            /* GR_PortOpen(g_reportPort, ...) there, 1018:0108 */
#define RA_BLANK_DLG 0x11880036u            /* the same in OpenBlankReportScreen 1188:0000 (D7c's openers) */
#define RA_BLANK_PORT 0x118800C6u
#define RA_TITLE 0x10180234u                /* DrawReportHeader's DrawCenteredShadowedScreenText, 1018:022F */
#define RA_CS_PROCESS 0x1018214Du           /* ShowCityStatus's ProcessCity(city, -1), 1018:2148 */
#define RA_CS_STATS 0x10182287u             /* its DrawScreenText of the stats line at x 80, 1018:2282 */
#define RA_CS_UNIT 0x101822F1u              /* the unit's name at x 172, 1018:22EC */
#define RA_CS_TRUNC 0x101823DAu             /* TruncateStringToLogicalWidth(improvement, 96), 1018:23D5 */
#define RA_CS_IMPR 0x101823EEu              /* the improvement's name at x 172, 1018:23E9 */
/* ---- extension D7b: the advisors' reports (core/seg003_1010.c, seg003_1010_r.c, seg004_1018_r.c, seg007_1030_p2.c) */
#define RA_PORTRAIT_PAL 0x10182519u         /* DrawAdvisorPortrait 1018:24C5's AnimatePaletteFromGrPort, 1018:2514 */
#define RA_PORTRAIT_TILE 0x1018259Fu        /* its DrawTile(g_advisorShapes[n], port, x, y, 0), 1018:259A */
#define RA_INFO_POLL 0x10181646u            /* ShowIntelligenceAdvisor's PollMouseClick, 1018:1641 */
#define RA_TR_PROCESS 0x10180D25u           /* ShowTradeReport's ProcessCity(city, -1), 1018:0D20 */
#define RA_AT_PROCESS 0x10181E35u           /* ShowAttitudeAdvisor's ProcessCity(city, -1), 1018:1E30 */
#define RA_AT_NAME 0x10181E6Cu              /* its DrawScreenText of the city's name at x 10, 1018:1E67 */
#define RA_PEOPLE_HAPPY 0x10308391u         /* DrawCityPeopleRow 1030:830C's DrawTile of a happy citizen, 1030:838C */
#define RA_PEOPLE_CONTENT 0x103083E4u       /* of a content one, 1030:83DF */
#define RA_PEOPLE_UNHAPPY 0x10308455u       /* of an unhappy one, 1030:8450 */
#define RA_PEOPLE_SPECIAL 0x103084A5u       /* of a specialist, 1030:84A0 */
#define RA_SHAPE_TILE 0x11E806D8u           /* DrawShapeAndFlush 11E8:0000's DrawTile, 11E8:06D3 (inside DrawMapSprite:
                                               the replay's sprite) */
#define RA_ICON_TILE 0x10308521u            /* DrawImprovementIconLogical's DrawTile, 1030:851C (the replay's icon) */
#define VA_ADVISOR_SHAPES 0x14200128u       /* g_advisorShapes[4] */
#define VA_CITIES 0x142054FCu               /* g_cities[128], 1Ch bytes each (DOS DGROUP:70EC) */
#define SZ_CITY 0x1Cu
#define OF_CITY_SIZE 0x7u                   /* the size byte (DOS DGROUP:70F3 + 1Ch city) */
#define VA_UNHAPPY_OVERFLOW 0x126000AEu     /* g_unhappyOverflow (DOS DGROUP:6542: R:0D12:2B90..2BBF, 6FC3) */
#define PORTRAIT_X IM_PORTRAIT_X            /* G#20 of the advisor's portrait */
#define PORTRAIT98 IM_PORTRAIT98            /* OPT-GFX-PC98-05: the first advisor's sprite in BASE2 */
#define PORTRAIT_Y IM_PORTRAIT_Y
/* ---- end of extension D7b ---- */
/* ---- extension D7c: the World reports and the historian (core/seg017_1080.c, seg009_1040_p2.c, seg050_1188_p1.c,
 * seg050_1188_p2.c, seg018_1088_p2.c; the return addresses from claude/src/asm) ---- */
#define ROW_WONDERS 73u
#define ROW_TOP5 74u
#define ROW_WORLD 76u
#define ROW_HISTORIAN 123u
#define RA_T5_NAME 0x10800BE2u              /* ShowTopFiveCities's DrawCenteredScreenText of a row, 1080:0BDD */
#define RA_T5_PROCESS 0x10800BEDu           /* its ProcessCity(city, -1) in the drawing loop, 1080:0BE8 */
#define RA_SC_PROCESS 0x1040137Bu           /* ShowCivilizationScore's ProcessCity(city, -1), 1040:1376 */
#define RA_HI_PROCESS 0x11880F0Du           /* ShowHistorianReport's, 1188:0F08 */
#define RA_DE_PROCESS 0x118813BAu           /* ShowDemographicsReport's, 1188:13B5 */
#define RA_PALACE_TILE 0x10881D84u          /* DrawMiniPalace 1088:1A82's DrawTile of a slot, 1088:1D7F */
#define VA_WONDER_CITIES 0x12D8393Eu        /* g_wonderCities[22] (DOS DGROUP:6EA8) */
#define VA_SCORE_SPACING 0x142007DCu        /* g_scoreRowSpacing */
#define OF_CITY_OWNER 0xBu                  /* the owner byte (DOS DGROUP:70F7 + 1Ch city) */
#define HISTORIAN_PALACE_X IM_HI_PALACE_X
/* ---- end of extension D7c ---- */
/* ---- extension D7m: the end of the game (core/seg050_1188_p1_r.c, seg017_1080.c, seg048_1178.c, seg048_1178_r.c,
 * seg049_1180_p1.c, seg049_1180_p1_r.c; the return addresses from claude/src/asm) ---- */
#define ROW_REPLAY 103u
#define ROW_RATING 120u
#define ROW_GRAPH 122u
#define RA_RATING_DLG 0x1080077Cu           /* ShowCivilizationRatingRanking's GR_DialogOpen(148, ...), 1080:0777 */
#define RA_REPLAY_ASK 0x118001A1u           /* ChooseReplayModeAndOpenWindow's ShowTextDialog(DSTR 389Eh, 64h, 50h),
                                               1180:019C */
#define RA_REPLAY_DLG 0x118001D9u           /* its GR_DialogOpen(148, ...), 1180:01D4 */
#define RA_REPLAY_PORT 0x1180024Cu          /* its GR_PortOpen(g_replayPort, ...), 1180:0247 */
#define RA_REPLAY_SQUARE 0x11801361u        /* RedrawReplayTerritory's CopyPortToWindow of a square, 1180:135C */
#define RA_REPLAY_POLL 0x11800DCDu          /* PlayReplay's PollMouseClick after each event, 1180:0DC8 */
#define VA_DIFFICULTY 0x12D842F6u           /* g_difficultyLevel (DOS DGROUP:6B86) */
#define VA_REPLAY_MODE 0x1390009Cu          /* g_replayMode (DOS DGROUP:680A) */
#define VA_REPLAY_CIV 0x1390009Au           /* g_replayEventCiv (DOS DGROUP:6810) */
#define VA_REPLAY_LEN 0x13880000u           /* g_replayLogLength (DOS DGROUP:40DC) */
#define VA_REPLAY_LOG 0x139003AFu           /* g_replayLog (DOS seg [6424h]:26FC) */
#define VA_MESSAGE 0x12D824FAu              /* g_messageText (DOS DGROUP:BA06) */
#define REPLAY_QUIET 4                      /* g_replayMode 4: nothing drawn (O9:0027, 0111, 08A9, 0AD0) */
#define REPLAY_FILE 3                       /* g_replayMode 3: written to a file (O9:0037..0085: DOS creates its file
                                               before the map; the core asks for the name first, RunReplayMenu) */
#define REPLAY_FONT 1                       /* O9:0000 sets no font: the font in effect in play, 1 (10.1, inferred) */
#define EFFECT_BORDER "border"              /* B 9.3: the ornamental border's tile choice (R:0866:260E via
                                               R:1DC4:005D), as pdos_scn_init.c and pdos_scn_slots.c name it */
/* ---- end of extension D7m ---- */
/* ---- extension D7n: the conqueror ending (core/seg049_1180_p2.c ShowConquerorEnding 1180:152F,
 * seg049_1180_p2_r.c ShowConqueredCivLeader 1180:17E9; the return addresses from claude/src/asm/seg049_1180.asm) */
#define ROW_CONQ 114u
#define RA_CONQ_DLG 0x1180154Bu             /* ShowConquerorEnding's GR_DialogOpen(148, 41h, ...), 1180:1546 */
#define RA_CONQ_PORT 0x1180159Bu            /* its GR_PortOpen(&g_replayPort, ...), 1180:1596 */
#define RA_CONQ_HAILS 0x118016D9u           /* DrawCenteredShadowedScreenText(DSTR 39AEh, A0h, 97h, 17h), 1180:16D4 */
#define RA_CONQ_NAME 0x11801722u            /* the leader's name + DSTR 39C5h at (A0h, A7h), 1180:171D */
#define RA_CONQ_STRIP 0x11801764u           /* CopyPortToWindow of the caption strip (0, D4h, 200h, 140h), 1180:175F */
#define RA_CL_LINE1 0x11801E31u             /* ShowConqueredCivLeader's year line at (A0h, 97h), 1180:1E2C */
#define RA_CL_LINE2 0x11801E86u             /* its victim line at (A0h, A7h), 1180:1E81 */
#define RA_CL_TEXT 0x11801EBBu              /* its CopyPortToWindow of the caption strip, 1180:1EB6 */
#define RA_CL_WHOLE 0x11801FA5u             /* the whole background (the portrait gone, the new head), 1180:1FA0 */
#define VA_PLAYER_CIV_ID 0x12D84454u        /* g_playerCivId[8] (int; DOS DGROUP:D7F4) */
#define VA_TRIBE_PORTRAIT 0x13600008u       /* g_tribePortraitIndices[16] (signed bytes; DOS DGROUP:3938) */
#define VA_TROPHY_COUNT 0x139003A0u         /* g_conquestTrophyCount (a signed byte; DOS DGROUP:B1D4) */
#define VA_TROPHY_SLOTS 0x139003A1u         /* g_conquestTrophySlots[14] (DOS es:[642C]:37C4) */
#define CONQ_TEXT 96                        /* a line read (g_messageText: 1180:1DA3..1E16, 16BE..1707) */
/* ---- end of extension D7n ---- */

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define OF_PORT_BITMAP 0x1Au                /* a GrPort's graf hBitmap (pdos_shadow.h, D6a) */
#define VA_HUMAN 0x12D84300u                /* g_humanPlayer */
#define VA_GOVERNMENT 0x12D83B8Au           /* g_government[8] (int) */
#define VA_KNOWN_ADV 0x12D83F0Eu            /* g_civKnownAdvances[8][5] (words) */
#define ADVANCE_MODERN IM_ADV_MODERN        /* GetCourtStyle 1160:34C1; O5:1B3A's test (CORRESPONDENCE 3) */

/* the DOS frame (O14:001C; SCENES-PLAY 7.14) */
#define TITLE_X IM_TITLE_X
#define TITLE_Y IM_TITLE_Y
#define TITLE_COLOUR ((uint16_t)IM_TITLE_C)
#define PROD_X IM_PROD_X                    /* O14:186F's production column */
#define PROD_COLOUR IM_PROD_C               /* DOS draws the column as one string */
#define TEXT_MAX 160
#define ROP_SRCCOPY 0x00CC0020u             /* BitBlt's SRCCOPY (the engine's ROP_SRCCOPY_V) */

/* the report table: the rows whose report this renderer draws (D7b..D7c add theirs) */
typedef struct ReportDef {
    uint16_t row;                           /* the opener's scene row */
    uint16_t probe;                         /* its entry key */
    uint8_t exit_kind;                      /* decision 3 (pdos_fx.h) */
    const char *dos;                        /* the DOS routine */
    int8_t bg;                              /* extension D7b: the DOS background where it differs, -1 the core's */
} ReportDef;
/* the exits: O14:013B, R:0866:25D7 (no fade) or R:0238:1B44; 0 where the program clears its register for the colour */
static const ReportDef g_defs[] = {
    {67u, (uint16_t)OBS_P_ShowCityStatus, (uint8_t)PDOS_EXIT_NONE, "O14:186F", -1},
    {68u, (uint16_t)OBS_P_ShowMilitaryReport, (uint8_t)PDOS_EXIT_NONE, "O14:03AD", -1},
    {69u, (uint16_t)OBS_P_ShowIntelligenceAdvisor, (uint8_t)PDOS_EXIT_NONE, "O14:0D43", IM_BG_INT},
    {70u, (uint16_t)OBS_P_ShowAttitudeAdvisor, (uint8_t)PDOS_EXIT_NONE, "O14:15F4", -1},
    {71u, (uint16_t)OBS_P_ShowTradeReport, (uint8_t)PDOS_EXIT_NONE, "O14:07F1", -1},
    {72u, (uint16_t)OBS_P_ShowScienceReport, (uint8_t)PDOS_EXIT_NONE, "O14:014B", -1},
    {73u, (uint16_t)OBS_P_ShowWondersOfTheWorld, (uint8_t)PDOS_EXIT_NONE, "O12:080D", IM_BG_WON},
    {74u, (uint16_t)OBS_P_ShowTopFiveCities, (uint8_t)PDOS_EXIT_NONE, "O3:09AC", IM_BG_TOP5},
    {75u, (uint16_t)OBS_P_ShowCivilizationScore, (uint8_t)PDOS_EXIT_1B44, "O20:0CA9", IM_BG_SCORE},
    {76u, (uint16_t)OBS_P_ShowWorldMap, (uint8_t)PDOS_EXIT_NONE, "O12:0000", 0},
    {77u, (uint16_t)OBS_P_ShowDemographicsReport, (uint8_t)PDOS_EXIT_NONE, "O12:0D6D", IM_BG_DEMO},
    {123u, (uint16_t)OBS_P_ShowHistorianReport, (uint8_t)PDOS_EXIT_NONE, "O12:09E2", IM_BG_HIST},
    {122u, (uint16_t)OBS_P_ShowPowerGraph, (uint8_t)PDOS_EXIT_NONE, "O12:0573", IM_BG_GRAPH},
    {103u, (uint16_t)OBS_P_RunReplayMenu, (uint8_t)PDOS_EXIT_NONE, "O9:0000", 0},
    {120u, (uint16_t)OBS_P_ShowCivilizationRatingRanking, (uint8_t)PDOS_EXIT_NONE, "O3:065D", IM_BG_RATE},
    {114u, (uint16_t)OBS_P_ShowConquerorEnding, (uint8_t)PDOS_EXIT_1B44, "O9:0DDE", 0},
};
#define NDEFS ((int)(sizeof g_defs / sizeof g_defs[0]))

/* ---- the queries ------------------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

static int def_font(uint32_t ra)
{
    return pdos_fontmap_logical(ra, NULL);
}
#else
static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static int def_font(uint32_t ra)
{
    (void)ra;
    return 0;
}
#endif

static const PdosPic *def_pic(int file)
{
    return pdos_assets_status() == PDOS_OK ? pdos_pic(file) : NULL;
}

static uint16_t def_u16(int table, uint32_t i)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_u16(table, i) : 0u;   /* extension D7b */
}

static PdosReportQ g_q = {def_read, def_font, def_pic, def_u16};

void pdos_report_set_query(const PdosReportQ *q)
{
    g_q.read = def_read;
    g_q.font = def_font;
    g_q.pic = def_pic;
    g_q.u16 = def_u16;
    if (q != NULL) {
        if (q->read != NULL) {
            g_q.read = q->read;
        }
        if (q->font != NULL) {
            g_q.font = q->font;
        }
        if (q->pic != NULL) {
            g_q.pic = q->pic;
        }
        if (q->u16 != NULL) {
            g_q.u16 = q->u16;
        }
    }
}

/* ---- state ------------------------------------------------------------------------------------------------------- */
static struct {
    const ReportDef *def;                   /* the open report of the table, NULL none */
    uint8_t shown;                          /* page 0 holds it, its rows ready */
    uint8_t opening;                        /* between the frame's entry and GR_DialogOpen's exit: the next dialog 148
                                               is the report window */
    uint8_t bg;                             /* the DOS background (the opener's argument; O14:186F passes 8) */
    uint16_t wnd;                           /* the report window, 0 none */
    uint16_t bmp;                           /* the report port's bitmap, 0 none */
    uint32_t port;                          /* the report port (GR_PortOpen's argument at its entry) */
    uint8_t ready25;                        /* row 25's readiness before the report (restored at its end) */
    int8_t hold97;                          /* ProcessCity(city, -1) open: row 97's readiness before it, -1 none */
    char title[TEXT_MAX];                   /* the title of the open DrawReportHeader (its text at the entry) */
    uint8_t title_set;
    int title_font;                         /* its DOS font (the font map at the text's site, read at the entry) */
    /* the production column's pen (City Status) */
    uint8_t pen_set;
    int16_t pen_x, pen_y;
    int pen_font;
    char trunc[TEXT_MAX];                   /* TruncateStringToLogicalWidth's original at RA_CS_TRUNC */
    int16_t trunc_w;
    uint8_t trunc_set;
    /* ---- extension D7b ---- */
    uint8_t pen_colour;                     /* the pen text's DOS colour (City Status: PROD_COLOUR) */
    uint8_t pen_multi;                      /* the pen goes on after a pen text (the advisors'), else one text */
    uint8_t exit_kind;                      /* the report's exit kind (the def's; 1B44 after a dossier) */
    uint8_t info_wait;                      /* Intelligence's wait for INFO (O14:1079..10B8): the pointer shown */
    uint8_t nest;                           /* a nested report window (the dossier, O14:1164) over the report */
    uint16_t outer_wnd, outer_bmp;          /* the report's own window and bitmap while the dossier shows */
    uint32_t outer_port;
    uint8_t outer_bg;
    uint8_t label_open;                     /* DrawBeveledLabelBox 1030:8C11 open (R:0D12:71BF's colours) */
    int16_t label[6];                       /* its DOS colours: the fill, the lines from the top on, the text */
    uint8_t portrait_open;                  /* DrawAdvisorPortrait's Windows panel: 1 open, 2 its DrawTile seen */
    uint8_t tile_open;                      /* a DrawTile on the report port: its copies dropped (DOS shape drawn) */
    uint16_t tile_bmp[4];                   /* the bitmaps made inside it: its buffer (11A8:12D5), or its image and
                                               mask (11A8:0F2C, 116C) */
    uint8_t ntile_bmp;
    int16_t row_y;                          /* Attitude: the row's y (its name's, O14:1692) */
    int16_t rows;                           /* Attitude: the rows so far (the stagger, O14:16A5, 1752) */
    int16_t city;                           /* Attitude: the row's city (ProcessCity's argument) */
    uint8_t tile_first;                     /* Attitude: the row's next citizen is its first */
    int16_t pw, pd;                         /* the row's citizen pitch: Windows (device, 1030:8337), DOS
                                               (R:0D12:6EE9..6F04) */
    int16_t win_prev, dos_prev;             /* the last citizen's Windows and DOS x */
    int16_t unhappy_i;                      /* the unhappy citizens drawn in the row */
    int16_t overflow;                       /* g_unhappyOverflow at the row's first unhappy citizen */
    /* ---- extension D7c ---- */
    uint8_t quiet;                          /* Wonders with no wonder built: DOS draws nothing (O12:080D's y stays 999),
                                               the A frame stays while the report waits; its surfaces' events dropped */
    uint8_t pal_open;                       /* the historian's DrawMiniPalace open (its line and tiles dropped) */
    int16_t pal_y;                          /* its device y argument ((lineY - 4) * 16 / 10, 1188:118B) */
    int16_t pal_x;                          /* its device x argument (slot i at x + 14 i, 1088:1D1A) */
    uint16_t pal_h[9];                      /* the slots' DrawTile handles */
    uint8_t t5_set;                         /* Top 5: a row's name waits for its city (its DOS colour) */
    int16_t t5_x, t5_y;
    int t5_font;
    char t5_text[TEXT_MAX];
    /* ---- extension D7m ---- */
    int16_t rank, score, pct;               /* the rating: O3:065D's rank (-1 none), the score and the percentage */
    uint8_t replay_map;                     /* the replay: PlayReplay's map drawn (the log read) */
    int16_t log_len;                        /* the log's bytes (g_replayLogLength, at most PDOS_REPLAY_LOG) */
    int16_t log_at;                         /* the event PlayReplay is in (its first byte), -1 past the end */
    int16_t log_next;                       /* the next event's byte */
    PdosReplayEvent ev;                     /* the event at log_at */
    uint8_t region_done;                    /* its territory drawn (types 1 and 9) */
    uint8_t defer;                          /* mode 3: the view waits for PlayReplay (the core's save dialog first) */
} g;
/* extension D7m: the replay's map and log (read at PlayReplay's entry) */
static PdosReplayMap g_rmap;
static uint8_t g_rlog[PDOS_REPLAY_LOG];
static PdosReportDiag g_d;
static uint64_t g_now_us;                   /* the time of the last event or probe seen (a copy's time) */
static char g_line[1024];                  /* extension D7m: 512 -> 768 (the D7m fields); D7n: 1024 */
static void (*g_log)(void *ctx, const struct PdosLogStep *s);
static void *g_log_ctx;
static uint8_t g_mark_wnd;                  /* the shadows' contexts: the report window, its port */
static uint8_t g_mark_port;
/* extension D7b: the advisors' reports (below) */
static int report_place(PdosReplaySite *st, PdosShadow *dst, void *ctx);
/* OPT-GFX-PC98-05: the PC-98's reports (below) */
static int p98(void);
static uint8_t map98(uint8_t c);
static uint8_t bg98(uint16_t row, uint8_t bg);
static void recolour98(PdosReplaySite *st);
static void d7b_enter(const ObsProbe *p);
/* extension D7c: the World reports and the historian (below) */
static int d7c_drop(const void *mark, int copy);
static void d7c_enter(const ObsProbe *p);
static int d7c_hold_ra(uint32_t ra);
static void world_map(uint64_t t_us);
static void palace(void);
/* extension D7m: the end of the game (below) */
static int d7m_drop(const void *mark, uint16_t op, int copy);
static void d7m_opened(const ObsProbe *p);
static void d7m_enter(const ObsProbe *p);
static void d7m_view_end(uint64_t t_us);
static void fame_palette(uint64_t t_us);
/* extension D7n: the conqueror ending (below) */
static int d7n_declined(uint8_t kind, uint16_t key);
static void d7n_enter(const ObsProbe *p);
static void d7n_event(const ObsEvent *e);
static void d7n_run(uint64_t t_us);
static void d7n_end(uint64_t t_us);
static void d7n_reset(void);
static void d7n_set_log(void);

static void log_step(const char *op, const char *dos, int32_t arg, uint64_t t_us)
{
    PdosLogStep s;
    if (g_log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos;
    s.seq = (uint8_t)PDOS_SEQ_INTRO;        /* no timeline of its own (TS): a probe step, as the Hall of Fame's */
    s.frame = 0u;
    s.us = t_us;
    s.arg = arg;
    g_log(g_log_ctx, &s);
}

void pdos_report_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
    d7n_set_log();                                   /* extension D7n: the leader's timeline steps too */
}

/* ---- reads ------------------------------------------------------------------------------------------------------- */
static uint16_t rd16(uint32_t vptr, int *ok)
{
    uint8_t b[2] = {0u, 0u};
    if (g_q.read(vptr, b, 2u) != 2u) {
        *ok = 0;
        return 0u;
    }
    return (uint16_t)(b[0] | (b[1] << 8));
}

static uint32_t at(uint32_t vptr, uint32_t off)
{
    return (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
}

static int16_t arg16(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    return (int16_t)rd16(at(p->arg_base, 2u * i), &ok);
}

static uint32_t arg32(const ObsProbe *p, unsigned i)
{
    int ok = 1;
    uint32_t lo = rd16(at(p->arg_base, 2u * i), &ok);
    uint32_t hi = rd16(at(p->arg_base, 2u * i + 2u), &ok);
    return lo | (hi << 16);
}

/* a NUL-terminated string at a far pointer, at most max - 1 bytes */
static void rd_text(uint32_t vptr, char *dst, uint32_t max)
{
    uint32_t i;
    dst[0] = '\0';
    for (i = 0u; vptr != 0u && i + 1u < max; i++) {
        uint8_t c = 0u;
        if (g_q.read(at(vptr, i), &c, 1u) != 1u || c == 0u) {
            break;
        }
        dst[i] = (char)c;
    }
    dst[i < max ? i : max - 1u] = '\0';
}

static int font_at(uint32_t ra)
{
    int f = g_q.font(ra);
    return f > 0 ? f : 1;                   /* 10.1: font 1 in play (inferred), as the replay's fallback */
}

/* ---- page 0 ------------------------------------------------------------------------------------------------------ */
/* OPT-GFX-PC98-05: coordinates are DOS pixels of either surface (the window's shadow may be the PC-98 driver's page 0,
 * of k 2) */
static void fill(PdosSurf *s, int32_t l, int32_t t, int32_t r, int32_t b, uint8_t c)
{
    int32_t k = pdos_surf_unit(s);
    int32_t y;
    if (l < 0) {
        l = 0;
    }
    if (t < 0) {
        t = 0;
    }
    if (r > s->w / k) {
        r = s->w / k;
    }
    if (b > s->h / k) {
        b = s->h / k;
    }
    if (l >= r || t >= b) {
        return;
    }
    if (pdos_surf_ega(s) != NULL) {
        c = pdos_ega_plain(c);              /* OPT-GFX-EGA-05: O14:001C's E#39 on EGA takes bits 0..3 */
    }
    for (y = k * t; y < k * b; y++) {
        memset(s->px + (size_t)y * (size_t)s->stride + (size_t)(k * l), c, (size_t)(k * (r - l)));
    }
    pdos_surf_dirty(s, k * l, k * t, k * r, k * b);
}

/* [l, r) x [t, b) of src to the same place of dst (both clipped) */
static void copy_same(PdosSurf *dst, const PdosSurf *src, int32_t l, int32_t t, int32_t r, int32_t b)
{
    if (dst != src) {
        (void)pdos_surf_copy_units(dst, l, t, src, l, t, r, b);
    }
}

/* the window's shadow changed in [l, r) x [t, b): page 0 shows it (its client is the N canvas, 320 x 200) */
static void show(PdosShadow *w, int32_t l, int32_t t, int32_t r, int32_t b)
{
    if (!g.shown || w == NULL) {
        return;
    }
    copy_same(&pdos_mn()->page[0], pdos_shadow_surf(w), l, t, r, b);
    pdos_compose_note_n_drawn();
}

/* ---- the shadow owner "report" (draft B 7.5) --------------------------------------------------------------------- */
/* extension D7b: a bitmap made inside the report's DrawTile while it runs */
static int tile_made(uint16_t key)
{
    unsigned i;
    if (!g.tile_open || !g.shown) {
        return 0;
    }
    for (i = 0u; i < g.ntile_bmp; i++) {
        if (g.tile_bmp[i] == key) {
            return 1;
        }
    }
    return 0;
}

static int own_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set, PdosShadowRes *res,
                     void **sctx, void *ctx)
{
    int32_t w = pdos_shadow_logical_size(dev_w);
    int32_t h = pdos_shadow_logical_size(dev_h);
    int c = pdos_news_claim(kind, key, dev_w, dev_h, rule_set, res, sctx);   /* extension D7i: the newspaper, the
                                                                               cabinet, the discovery, the quiz */
    (void)ctx;
    if (c != 0) {
        return c;
    }
    if (rule_set != PDOS_RS_DOS || g.def == NULL || key == 0u) {
        return 0;
    }
    if (kind == PDOS_SK_WINDOW && key == g.wnd) {
        *sctx = &g_mark_wnd;
    } else if (kind == PDOS_SK_BITMAP && key == g.bmp) {
        *sctx = &g_mark_port;
    } else if (kind == PDOS_SK_BITMAP && tile_made(key)) {
        return -1;                          /* extension D7b: a bitmap of the report's DrawTile (its buffer, 11A8:12D5:
                                               the destination copied in, the tile composed as raw bits, copied
                                               back): no DOS counterpart, no shadow (pdos_shadow.h) */
    } else if (d7n_declined(kind, key)) {
        return -1;                          /* extension D7n: a bitmap the conqueror ending made (the background, the
                                               leader's ports and tiles): page 0 holds DOS's screen, no shadow */
    } else {
        return 0;
    }
    res->res = PDOS_RES_LOGICAL;
    res->w = w < 1 ? 1 : w;
    res->h = h < 1 ? 1 : h;
    res->unit = (uint8_t)(p98() ? 2u : 1u);         /* OPT-GFX-PC98-05: the PC-98 program's pixels drawable */
    return 1;
}

/* the pen text of the production column (DrawTextAtPen 10D8:002D at 1018:24A3): DOS's one string goes on after the
 * name at PROD_X in colour 15.  Extension D7b: the advisors' pen texts in their DOS colour (one string in DOS), the pen
 * going on after each */
static int pen_text(PdosShadow *s, const ObsDraw *d)
{
    char raw[TEXT_MAX];
    uint8_t txt[TEXT_MAX];
    uint32_t n = d->text_len < TEXT_MAX - 1u ? d->text_len : TEXT_MAX - 1u;
    PdosPort port;
    if (!g.pen_set) {
        return 0;
    }
    memset(raw, 0, sizeof raw);
    if (d->text_vptr == 0u || n == 0u || g_q.read(d->text_vptr, raw, n) != n) {
        return 0;
    }
    raw[n] = '\0';
    (void)pdos_fold((const uint8_t *)raw, strlen(raw), txt, sizeof txt);
    port = pdos_shadow_port(s);
    port.font = (uint16_t)g.pen_font;
    if (g.pen_multi) {                      /* extension D7b */
        g.pen_x = pdos_text_t(&port, txt, g.pen_x, g.pen_y, g.pen_colour);
    } else {
        (void)pdos_text_t(&port, txt, g.pen_x, g.pen_y, g.pen_colour);
        g.pen_set = 0u;                     /* one pen text a row */
    }
    g_d.pens++;
    return 1;
}

static int own_draw(PdosShadow *s, const struct ObsDraw *d, void *ctx)
{
    void *mark = pdos_shadow_ctx(s);
    (void)ctx;
    if (pdos_news_owns(s)) {
        pdos_news_absorb();                 /* extension D7i: page 0 holds DOS's screen (pdos_scn_news) */
        return 1;
    }
    if (mark == (void *)&g_mark_port && (g.portrait_open != 0u || g.tile_open)) {
        g_d.dropped++;                      /* extension D7b: DrawAdvisorPortrait's panel, a DrawTile's bits */
        return 1;
    }
    if (d7c_drop(mark, 0)) {
        g_d.dropped++;                      /* extension D7c: a quiet report, the World Map's port, the historian's
                                               mini palace (their DOS forms are drawn by this module) */
        return 1;
    }
    if (d7m_drop(mark, d->op, 0)) {
        g_d.dropped++;                      /* extension D7m: the rating's and the replay's surfaces, the power graph's
                                               polylines (their DOS forms are drawn by this module) */
        return 1;
    }
    if (d->op == OBS_OP_FILLRECT) {
        /* OpenReportScreenWithHeader's FillRect of the window, DrawReportHeader's of the port: O14:001C's fill */
        PresentRect r = pdos_shadow_map_rect(PDOS_RES_LOGICAL, d->rect.l, d->rect.t, d->rect.r, d->rect.b);
        fill(pdos_shadow_surf(s), r.l, r.t, r.r, r.b, g.bg);
        if (mark == (void *)&g_mark_wnd) {
            g_d.fills_window++;
            show(s, r.l, r.t, r.r, r.b);
        } else {
            g_d.fills_port++;
        }
        return 1;
    }
    if (d->op == OBS_OP_TEXTOUT && mark == (void *)&g_mark_port && pen_text(s, d)) {
        return 1;
    }
    g_d.other++;
    return 0;                               /* anything else stays the engine's: unexplained (7.6) */
}

/* CopyPortToWindow (a SRCCOPY BitBlt): a logical source's shadow to the window's, pixel for pixel as the engine's
 * copy maps it (7.4: each destination pixel's device position, L(d) of the source's), then to page 0.  The source is
 * the report port's shadow (or any logical shadow: a port whose bitmap was shadowed before the report) */
static int own_copy(PdosShadow *dst, PdosShadow *src, const struct ObsDraw *d, void *ctx)
{
    PresentRect r;
    int32_t x, y;
    PdosSurf *ds;
    const PdosSurf *ss;
    (void)ctx;
    if (pdos_news_owns(dst) || pdos_news_owns(src)) {
        pdos_news_absorb();                 /* extension D7i: the scene's copies (page 0 holds DOS's screen) */
        return 1;
    }
    if (dst != NULL && pdos_shadow_ctx(dst) == (void *)&g_mark_port && (g.portrait_open != 0u || g.tile_open)) {
        g_d.dropped++;                      /* extension D7b: a DrawTile's copy (its DOS shape drawn at the entry) */
        return 1;
    }
    if (dst != NULL && d7c_drop(pdos_shadow_ctx(dst), 1)) {
        g_d.dropped++;                      /* extension D7c: a quiet report's copies; the World Map's (its window
                                               holds the DOS map) */
        return 1;
    }
    if (dst != NULL && d7m_drop(pdos_shadow_ctx(dst), d->op, 1)) {
        g_d.dropped++;                      /* extension D7m: the rating's and the replay's copies (page 0 holds
                                               their DOS screens) */
        return 1;
    }
    if (dst == NULL || src == NULL || dst == src || pdos_shadow_ctx(dst) != (void *)&g_mark_wnd ||
        pdos_shadow_res(src) != PDOS_RES_LOGICAL || d->rop != ROP_SRCCOPY) {
        return 0;                                    /* the engine's (or unexplained) */
    }
    ds = pdos_shadow_surf(dst);
    ss = pdos_shadow_surf(src);
    r = pdos_shadow_map_rect(PDOS_RES_LOGICAL, d->rect.l, d->rect.t, d->rect.r, d->rect.b);
    if (r.l < 0) {
        r.l = 0;
    }
    if (r.t < 0) {
        r.t = 0;
    }
    if (r.r > ds->w / pdos_surf_unit(ds)) {             /* OPT-GFX-PC98-05: DOS pixels of either surface */
        r.r = ds->w / pdos_surf_unit(ds);
    }
    if (r.b > ds->h / pdos_surf_unit(ds)) {
        r.b = ds->h / pdos_surf_unit(ds);
    }
    for (y = r.t; y < r.b; y++) {
        int32_t dev_y = pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, y) - d->rect.t;
        int32_t sy = pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, d->sy + (dev_y < 0 ? 0 : dev_y));
        for (x = r.l; x < r.r; x++) {
            int32_t dev_x = pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, x) - d->rect.l;
            int32_t sx = pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, d->sx + (dev_x < 0 ? 0 : dev_x));
            if (sx >= 0 && sy >= 0 && sx < ss->w / pdos_surf_unit(ss) && sy < ss->h / pdos_surf_unit(ss)) {
                pdos_surf_unit_put(ds, x, y, pdos_surf_unit_get(ss, sx, sy));
            }
        }
    }
    if (r.l < r.r && r.t < r.b) {
        pdos_surf_dirty(ds, r.l * pdos_surf_unit(ds), r.t * pdos_surf_unit(ds), r.r * pdos_surf_unit(ds),
                        r.b * pdos_surf_unit(ds));
        show(dst, r.l, r.t, r.r, r.b);
    }
    g_d.copies++;
    log_step("report_copy", g.def != NULL ? g.def->dos : "-", (int32_t)g_d.copies, g_now_us);
    return 1;
}

static const PdosShadowHooks g_hooks = {(uint8_t)PDOS_RSBIT(PDOS_RS_DOS), own_claim, own_draw, own_copy, NULL, NULL};

/* ---- the frame --------------------------------------------------------------------------------------------------- */
static const ReportDef *def_of(uint16_t probe)
{
    int i;
    for (i = 0; i < NDEFS; i++) {
        if (g_defs[i].probe == probe) {
            return &g_defs[i];
        }
    }
    return NULL;
}

static void set_rows(int on)
{
    pdos_scene_set_ready(g.def->row, on);
    pdos_scene_set_ready(ROW_FRAME, on);
    pdos_scene_set_ready(ROW_PICTURE, on ? 1 : (int)g.ready25);
}

/* OpenReportScreenWithHeader's entry inside a report of the table: O14:0000 (pointer hidden, page 0 saved) and
 * O14:001C's fill; the N frame from here */
static void begin(const ObsProbe *p)
{
    PdosPort *p0 = pdos_mach_port(pdos_mn(), 0);
    if (g.shown && !g.nest) {
        /* extension D7b: a nested report (ShowNestedCivDossier 1018:176C: the dossier, O14:1164's own O14:0000 over
           the page, which it saves to page 1; the report then ends with R:0238:1B44, O14:110A, 1147..114D) */
        g.outer_wnd = g.wnd;
        g.outer_bmp = g.bmp;
        g.outer_port = g.port;
        g.outer_bg = g.bg;
        g.nest = 1u;
        g.info_wait = 0u;
        g.exit_kind = (uint8_t)PDOS_EXIT_1B44;
        g_d.nests++;
    }
    /* (title far, background); extension D7c: OpenBlankReportScreen 1188:0000's only argument is the background */
    g.bg = (uint8_t)(arg16(p, p->id == OBS_P_OpenBlankReportScreen ? 0u : 2u) & 0xFF);
    if (g.def->bg >= 0) {
        g.bg = (uint8_t)g.def->bg;                  /* extension D7b: the DOS background (DOS-PROFILE row 69) */
    }
    if (p98()) {
        g.bg = bg98(g.def->row, g.bg);              /* OPT-GFX-PC98-05 */
        pdos_replay_set_p98_shadow(1);
    }
    g.opening = 1u;
    if (g.shown || g.quiet) {
        return;
    }
    if (g.def->row == ROW_WONDERS) {
        /* ---- extension D7c: O12:080D draws a page only for a built wonder (O12:0902..0925: g_wonderCities != -1;
           the first page's fill and title at O12:092A..095B); with none, y stays 999 and DOS waits over the play
           screen (O12:09CF..09D9) ---- */
        int w = 1;
        int ok = 1;
        while (w <= 21 && (int16_t)rd16(VA_WONDER_CITIES + 2u * (uint32_t)w, &ok) == -1) {
            w++;
        }
        if (ok && w > 21) {
            g.quiet = 1u;
            g_d.quiets++;
            log_step("report_quiet", g.def->dos, (int32_t)g.def->row, p->t_us);
            return;
        }
    }
    if (pdos_fx_return_active()) {
        /* extension D7m (a fix): a return fade still running (the Score's R:0238:1B44 before the end sequence's next
           report) is abandoned before the copy (C.9: the N scene shown completes it), so the N machine takes the play
           palette, not a frame of the fade; profile.c's return_check would abandon it at the same step */
        pdos_fx_return_abandon(&pdos_ma()->dac, p->t_us);
    }
    pdos_dac_copy_range(&pdos_mn()->dac, &pdos_ma()->dac, 0, 255);   /* PDOS_PAL_KEEP: the play palette */
    if (p0 != NULL) {
        pdos_fill_rect(p0, 0, 0, PDOS_N_W, PDOS_N_H, g.bg);
    }
    g.ready25 = (uint8_t)pdos_scene_is_ready(ROW_PICTURE);
    g.shown = 1u;
    set_rows(1);
    pdos_compose_note_n_drawn();
    g_d.opens++;
    log_step("report", g.def->dos, (int32_t)g.def->row, p->t_us);
}

static void end(uint64_t t_us)
{
    if (g.def == NULL) {
        return;
    }
    d7n_end(t_us);                                   /* extension D7n: the leader's timeline stops */
    pdos_replay_set_p98_shadow(0);                   /* OPT-GFX-PC98-05 */
    if (g.shown) {
        set_rows(0);
        if (g.hold97 >= 0) {
            pdos_scene_set_ready(ROW_CITY, g.hold97);
        }
        pdos_fx_exit_set(g.exit_kind);              /* the return trigger follows (GR_DialogClose's end) */
        g_d.ends++;
        log_step("report_end", "O14:013B", (int32_t)g.exit_kind, t_us);
    }
    memset(&g, 0, sizeof g);
    g.hold97 = -1;
}

/* DrawReportHeader's title drawn again: O14:003A..004E, R:0182:00B3 without a shadow, in the font in effect */
static void title(void)
{
    PdosShadow *s = pdos_shadow_find(PDOS_SK_BITMAP, g.bmp, PDOS_RS_DOS);
    uint8_t txt[TEXT_MAX];
    PdosPort port;
    int16_t lh;
    if (s == NULL || !g.title_set || pdos_shadow_ctx(s) != (void *)&g_mark_port) {
        return;
    }
    (void)pdos_fold((const uint8_t *)g.title, strlen(g.title), txt, sizeof txt);
    port = pdos_shadow_port(s);
    port.font = (uint16_t)g.title_font;
    lh = pdos_line_height((int)port.font);
    /* the replay's shadowed title (and its shadow row) go: the rows are the background again (nothing else is drawn
       there yet: the port was filled just before, the realm line follows) */
    fill(pdos_shadow_surf(s), 0, TITLE_Y, pdos_shadow_surf(s)->w, TITLE_Y + lh + 1, g.bg);
    pdos_text_centred(&port, txt, TITLE_X, TITLE_Y, TITLE_COLOUR);
    g.title_set = 0u;
    g_d.titles++;
}

/* the production column's pen: x after the DOS name, as the replay drew it */
static void pen_at(const ObsProbe *p)
{
    char raw[TEXT_MAX];
    uint8_t txt[TEXT_MAX];
    PdosPort port;
    g.pen_set = 1u;
    g.pen_colour = (uint8_t)PROD_COLOUR;             /* extension D7b: the pen's colour and its one text */
    g.pen_multi = 0u;
    g.pen_y = arg16(p, 3u);                          /* DrawScreenText(text far, x, y, colour) */
    g.pen_font = font_at(p->ra);
    if (p->ra == RA_CS_STATS) {
        g.pen_x = PROD_X;                            /* no production name: DOS draws BA06 (this line) at 172 */
        g.trunc_set = 0u;
        return;
    }
    if (p->ra == RA_CS_IMPR && g.trunc_set) {
        memcpy(raw, g.trunc, sizeof raw);
    } else {
        rd_text(arg32(p, 0u), raw, sizeof raw);
    }
    (void)pdos_fold((const uint8_t *)raw, strlen(raw), txt, sizeof txt);
    pdos_port_init(&port, &pdos_mn()->page[1], 1);   /* measuring only */
    port.font = (uint16_t)g.pen_font;
    if (p->ra == RA_CS_IMPR && g.trunc_set) {
        pdos_truncate(&port, txt, g.trunc_w);        /* R:1F4D:04F7's rule, as the replay (10.3) */
    }
    g.trunc_set = 0u;
    g.pen_x = (int16_t)(arg16(p, 2u) + pdos_text_width(&port, txt));
}

void pdos_report_on_probe(const ObsProbe *p)
{
    const ReportDef *d;
    g_now_us = p->t_us;
    d7n_run(p->t_us);                                /* extension D7n: the leader's timeline reaches the probe's time */
    if (p->id != OBS_P_CompositeTileToBuffer) {
        /* MODERN-02b's probe of CompositeTileToBuffer lies inside the DrawTile (DrawTileImpl 11A8:1333, 104A, between
           the buffer's copy in and its copy back to the port): not its end */
        g.tile_open = 0u;                            /* extension D7b: a DrawTile's events end at the next probe */
        g.ntile_bmp = 0u;
        if (g.portrait_open == 2u) {
            g.portrait_open = 0u;                    /* the portrait's DrawTile seen: its panel is over */
        }
    }
    if (p->phase == OBS_ENTER) {
        d = def_of(p->id);
        if (d != NULL) {
            if (g.def != NULL) {
                end(p->t_us);                        /* a report without its end (a lost window): forget it */
            }
            g.def = d;
            g.hold97 = -1;
            g.exit_kind = d->exit_kind;              /* extension D7b */
            d7m_opened(p);                           /* extension D7m: the rating's rank */
            return;
        }
        if (p->id == OBS_P_OpenReportScreenWithHeader || p->id == OBS_P_OpenBlankReportScreen) {
            /* every report: the page-2 portraits of the government at this use (O5:1AF6's state; the advisors'
               reports, D7b, draw them through pdos_prov's T1 rule) */
            (void)pdos_report_portraits();
        }
        if (p->id == OBS_P_InsertHallOfFameEntry) {
            fame_palette(p->t_us);                   /* extension D7m: L26, the Hall of Fame after the game */
        }
        if (g.def == NULL) {
            return;
        }
        switch (p->id) {
        case OBS_P_OpenReportScreenWithHeader:
        case OBS_P_OpenBlankReportScreen:
            begin(p);
            break;
        case OBS_P_GR_PortOpen:
            if (p->ra == RA_OPEN_PORT || p->ra == RA_BLANK_PORT || p->ra == RA_REPLAY_PORT ||   /* D7m: the replay's */
                p->ra == RA_CONQ_PORT) {                                                         /* D7n: the ending's */
                g.port = arg32(p, 0u);
            }
            break;
        case OBS_P_DrawCenteredShadowedScreenText:
            if (p->ra == RA_TITLE && g.shown) {
                rd_text(arg32(p, 0u), g.title, sizeof g.title);
                g.title_font = font_at(p->ra);       /* F18: the title's id 7 at this site -> 1 */
                g.title_set = 1u;
            }
            d7n_enter(p);                            /* extension D7n: the ending's and the leaders' lines */
            break;
        case OBS_P_TruncateStringToLogicalWidth:
            if (p->ra == RA_CS_TRUNC) {
                rd_text(arg32(p, 0u), g.trunc, sizeof g.trunc);
                g.trunc_w = arg16(p, 2u);
                g.trunc_set = 1u;
            }
            break;
        case OBS_P_DrawScreenText:
            if (p->ra == RA_CS_STATS || p->ra == RA_CS_UNIT || p->ra == RA_CS_IMPR) {
                pen_at(p);
            } else if (p->ra == RA_AT_NAME) {
                g.row_y = arg16(p, 3u);              /* extension D7b: the Attitude row's y */
            }
            break;
        case OBS_P_ProcessCity:
            /* extension D7b: the Trade and Attitude reports' ProcessCity(city, -1) too (O14:0A1D, 1666: R:0D12:0045
               (city, -1), a computation) */
            if ((p->ra == RA_CS_PROCESS || p->ra == RA_TR_PROCESS || p->ra == RA_AT_PROCESS ||
                 d7c_hold_ra(p->ra)) && g.shown && g.hold97 < 0) {
                g.hold97 = (int8_t)pdos_scene_is_ready(ROW_CITY);
                pdos_scene_set_ready(ROW_CITY, 1);
                g_d.city_holds++;
            }
            if (p->ra == RA_AT_PROCESS && g.shown) {
                g.city = arg16(p, 0u);               /* extension D7b: the Attitude row's city */
                g.rows++;
                g.tile_first = 1u;
                g.unhappy_i = 0;
            }
            d7c_enter(p);                            /* extension D7c: Top 5's row city */
            break;
        default:
            d7b_enter(p);                            /* extension D7b */
            d7c_enter(p);                            /* extension D7c */
            d7m_enter(p);                            /* extension D7m */
            d7n_enter(p);                            /* extension D7n */
            break;
        }
        return;
    }
    if (p->phase != OBS_EXIT || g.def == NULL) {
        return;
    }
    switch (p->id) {
    case OBS_P_GR_DialogOpen:
        if (p->ra == RA_OPEN_DLG || p->ra == RA_BLANK_DLG || p->ra == RA_RATING_DLG || p->ra == RA_REPLAY_DLG ||
            p->ra == RA_CONQ_DLG) {
            g.opening = 0u;                          /* extension D7m: and the rating's and the replay's; D7n: the
                                                        ending's */
        }
        break;
    case OBS_P_GR_PortOpen:
        if ((p->ra == RA_OPEN_PORT || p->ra == RA_BLANK_PORT || p->ra == RA_REPLAY_PORT || p->ra == RA_CONQ_PORT) &&
            g.port != 0u) {
            int ok = 1;
            uint16_t h = rd16(at(g.port, OF_PORT_BITMAP), &ok);
            g.bmp = ok ? h : 0u;
        }
        if (p->ra == RA_BLANK_PORT && g.def->row == ROW_WORLD && g.shown) {
            world_map(p->t_us);                      /* extension D7c: after the window's fill (1188:009D) */
        }
        break;
    case OBS_P_DrawMiniPalace:
        if (g.pal_open) {
            palace();                                /* extension D7c: the historian's mini palace */
        }
        break;
    case OBS_P_DrawCenteredShadowedScreenText:
        if (p->ra == RA_TITLE) {
            title();
        }
        break;
    case OBS_P_ProcessCity:
        if ((p->ra == RA_CS_PROCESS || p->ra == RA_TR_PROCESS || p->ra == RA_AT_PROCESS || d7c_hold_ra(p->ra)) &&
            g.hold97 >= 0) {
            pdos_scene_set_ready(ROW_CITY, g.hold97);
            g.hold97 = -1;
        }
        break;
    case OBS_P_DrawBeveledLabelBox:
        if (g.label_open) {
            g.label_open = 0u;                       /* extension D7b */
            g_d.labels++;
        }
        break;
    default:
        if (p->id == g.def->probe) {
            end(p->t_us);                            /* the opener returned (its window already gone) */
        }
        break;
    }
}

void pdos_report_on_event(const ObsEvent *e)
{
    g_now_us = e->t_us;
    d7n_event(e);                                    /* extension D7n: the bitmaps the ending makes */
    switch (e->type) {
    case OBS_DLG_CREATE:
        if (g.def != NULL && g.opening && e->hwnd != 0u && e->u.create.tmpl == 148u) {
            g.wnd = e->hwnd;                         /* the report window (GR_DialogOpen(0x94, ...)) */
        }
        break;
    case OBS_WND_CREATE:
        if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                            /* a recycled handle: the report's window is gone */
        }
        break;
    case OBS_BITMAP:
        if (g.tile_open && e->u.bmp.op == OBS_BMP_CREATE && g.ntile_bmp < 4u) {
            g.tile_bmp[g.ntile_bmp++] = e->u.bmp.hbmp;   /* extension D7b: made by the report's DrawTile */
        }
        break;
    case OBS_WND_DESTROY:
        if (e->hwnd != 0u && e->hwnd == g.wnd && g.nest) {
            /* extension D7b: the dossier's window: its O14:013B restores the page (R:0866:25D7 from page 1); the
               report's next CopyPortToWindow shows it again */
            g.wnd = g.outer_wnd;
            g.bmp = g.outer_bmp;
            g.port = g.outer_port;
            g.bg = g.outer_bg;
            g.nest = 0u;
        } else if (e->hwnd != 0u && e->hwnd == g.wnd && g.def != NULL && g.def->row == ROW_REPLAY) {
            d7m_view_end(e->t_us);                   /* extension D7m: CloseReplayWindow 1180:0297 (O9:0877): the
                                                        replay asks again (RunReplayMenu's loop) */
        } else if (e->hwnd != 0u && e->hwnd == g.wnd) {
            end(e->t_us);                            /* GR_DialogClose: the key took (O14:013B), the map follows */
        }
        break;
    default:
        break;
    }
}

int pdos_report_shown(void)
{
    return g.def != NULL && g.shown;
}

int pdos_report_active(void)
{
    return g.def != NULL && (g.shown || g.quiet);   /* extension D7c: also a quiet report (no N frame) */
}

uint16_t pdos_report_wnd(void)
{
    return pdos_report_active() ? g.wnd : 0u;       /* extension D7c: a quiet report's window too */
}

int pdos_report_pointer_hidden(void)
{
    /* extension D7b: O14:1079 shows it for the INFO wait; extension D7c: a quiet report hides it (O12:0813) */
    return pdos_report_active() && !g.info_wait;
}

int pdos_report_info_wait(void)
{
    return pdos_report_shown() && g.info_wait;      /* extension D7b */
}

void pdos_report_reset(void)
{
    if (g_q.read == NULL) {
        pdos_report_set_query(NULL);
    }
    memset(&g, 0, sizeof g);
    g.hold97 = -1;
    memset(&g_d, 0, sizeof g_d);
    g_now_us = 0u;
    pdos_replay_set_p98_shadow(0);                   /* OPT-GFX-PC98-05 */
    (void)pdos_shadow_hooks("report", &g_hooks, NULL);
    (void)pdos_prov_rule(PDOS_PROV_T1_PIC_LO, PDOS_PROV_T1_PIC_HI, pdos_prov_t1);
    pdos_replay_set_place(report_place, NULL);       /* extension D7b: the advisors' DOS positions */
    d7n_reset();                                     /* extension D7n */
}

const PdosReportDiag *pdos_report_diag(void)
{
    return &g_d;
}

/* " name value" appended at g_line[at] (no stdio: the include rule of gen/dos/registry.py; pdos_replay.c's helper);
 * the line is cut at the buffer's end and always terminated */
static size_t line_field(size_t at, const char *name, uint32_t v)
{
    char digits[10];
    size_t n = 0u;
    if (at + 1u < sizeof g_line) {
        g_line[at++] = ' ';
    }
    while (*name != '\0' && at + 1u < sizeof g_line) {
        g_line[at++] = *name++;
    }
    if (at + 1u < sizeof g_line) {
        g_line[at++] = ' ';
    }
    do {
        digits[n++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && n < sizeof digits);
    while (n > 0u && at + 1u < sizeof g_line) {
        g_line[at++] = digits[--n];
    }
    g_line[at] = '\0';
    return at;
}

const char *pdos_report_diag_line(void)
{
    const PdosFxReturnDiag *f = pdos_fx_return_diag();
    size_t at = 6u;
    memcpy(g_line, "report", 7u);
    at = line_field(at, "opens", g_d.opens);
    at = line_field(at, "ends", g_d.ends);
    at = line_field(at, "fills_window", g_d.fills_window);
    at = line_field(at, "fills_port", g_d.fills_port);
    at = line_field(at, "titles", g_d.titles);
    at = line_field(at, "pens", g_d.pens);
    at = line_field(at, "copies", g_d.copies);
    at = line_field(at, "city_holds", g_d.city_holds);
    at = line_field(at, "portraits", g_d.portraits);
    at = line_field(at, "portrait_none", g_d.portrait_none);
    at = line_field(at, "other", g_d.other);
    at = line_field(at, "return_none", f->taken[PDOS_EXIT_NONE]);
    at = line_field(at, "return_1b44", f->taken[PDOS_EXIT_1B44]);
    at = line_field(at, "return_1beb", f->taken[PDOS_EXIT_1BEB]);
    at = line_field(at, "fade_ended", f->ended);
    at = line_field(at, "fade_abandoned", f->abandoned);   /* extension D7b: the counters below */
    /* extension D7b */
    at = line_field(at, "placed", g_d.placed);
    at = line_field(at, "drawn_portraits", g_d.drawn_portraits);
    at = line_field(at, "citizens", g_d.citizens);
    at = line_field(at, "labels", g_d.labels);
    at = line_field(at, "dropped", g_d.dropped);
    at = line_field(at, "nests", g_d.nests);
    at = line_field(at, "info_waits", g_d.info_waits);
    at = line_field(at, "tile_unknown", g_d.tile_unknown);
    /* end extension D7b */
    /* extension D7c */
    at = line_field(at, "quiets", g_d.quiets);
    at = line_field(at, "world_maps", g_d.world_maps);
    at = line_field(at, "world_squares", g_d.world_squares);
    at = line_field(at, "world_unread", g_d.world_unread);
    at = line_field(at, "palaces", g_d.palaces);
    at = line_field(at, "names", g_d.names);
    /* end extension D7c */
    /* extension D7m */
    at = line_field(at, "graphs", g_d.graphs);
    at = line_field(at, "graph_segments", g_d.graph_segments);
    at = line_field(at, "ratings", g_d.ratings);
    at = line_field(at, "replays", g_d.replays);
    at = line_field(at, "replay_lines", g_d.replay_lines);
    at = line_field(at, "replay_regions", g_d.replay_regions);
    at = line_field(at, "replay_squares", g_d.replay_squares);
    at = line_field(at, "menu_same", g_d.menu_same);
    at = line_field(at, "menu_differs", g_d.menu_differs);
    at = line_field(at, "fame_palettes", g_d.fame_palettes);
    at = line_field(at, "end_unread", g_d.end_unread);
    /* end extension D7m */
    /* extension D7n */
    at = line_field(at, "conquests", g_d.conquests);
    at = line_field(at, "conq_leaders", g_d.conq_leaders);
    at = line_field(at, "conq_trophies", g_d.conq_trophies);
    at = line_field(at, "conq_texts", g_d.conq_texts);
    at = line_field(at, "conq_dissolves", g_d.conq_dissolves);
    at = line_field(at, "conq_finals", g_d.conq_finals);
    at = line_field(at, "conq_portrait_differs", g_d.conq_portrait_differs);
    at = line_field(at, "conq_trophy_differs", g_d.conq_trophy_differs);
    at = line_field(at, "conq_pic_missing", g_d.conq_pic_missing);
    (void)line_field(at, "conq_unread", g_d.conq_unread);
    /* end extension D7n */
    return g_line;
}

/* ---- extension D7b: the advisors' reports ------------------------------------------------------------------------
 * The bodies are the core's primitives drawn by the replay (D6b) on D7a's frame; a primitive is moved, recoloured or
 * drawn as one DOS string with its pen text only where the O14 listing draws it differently (BRIEF-d7 ruling 4), by
 * the call site of the core's primitive (pdos_replay_set_place).  The Windows-only decorations (DrawAdvisorPortrait's
 * sunken panel) are dropped; the portraits and the Attitude citizens are DOS shapes drawn at the DrawTile probe. */

/* the DOS colour of civilization civ: DGROUP:1946 + 2 civ (PDOS_T_CIV_MAIN_COLOUR) */
static uint8_t civ_colour(int civ)
{
    if (civ < 0 || civ > 7) {
        return 15u;
    }
    if (p98()) {
        /* OPT-GFX-PC98-05: the PC-98's D:1A2A wherever DOS reads [1946h + 2 civ] (its INFO box keeps DOS's
           arithmetic on it, OVL01 1000:69F6) */
        return (uint8_t)(pdos_shapes98_civ_colour(civ) & 0x0Fu);
    }
    return (uint8_t)(g_q.u16(PDOS_T_CIV_MAIN_COLOUR, (uint32_t)civ) & 0xFFu);
}

/* the core's colour argument civ + 10h (the game palette's civilization colours) as DOS's [1946h + 2 civ]; an EGA
 * colour 0..15 stays */
static uint8_t civ_of_win(int16_t c)
{
    return (c >= 0x10 && c <= 0x17) ? civ_colour(c - 0x10) : (uint8_t)(c & 0xFF);
}

/* ---- OPT-GFX-PC98-05: the PC-98's reports (docs/pc98-graphics-record.md 4.10) ----
 * On the PC-98 driver the report draws on shadows of k 2 in BASE.PIC's palette (page 0's entries 0..15).  Most
 * colours are DOS's numbers unchanged (OVL13, OVL14, OVL20 pass them raw); these differ: */
static int p98(void)
{
    return pdos_mn()->p98 != 0u;
}

/* D:1AE2, BASE.PIC's colour for a DOS EGA colour */
static uint8_t map98(uint8_t c)
{
    return c < 16u ? g_map98[c] : c;
}

/* the first page's background: Science's and the Score's are the PC-98's own, the others DOS's */
static uint8_t bg98(uint16_t row, uint8_t bg)
{
    if (row == 72u) {
        return (uint8_t)IM98_BG_SCI;
    }
    return row == 75u ? (uint8_t)IM98_BG_SCORE : bg;
}

static int text_prim(uint16_t id)
{
    return id == OBS_P_DrawScreenText || id == OBS_P_DrawShadowedScreenText || id == OBS_P_DrawScreenTextWithShadow ||
           id == OBS_P_DrawCenteredScreenText || id == OBS_P_DrawCenteredShadowedScreenText ||
           id == OBS_P_DrawCenteredScreenTextWithShadow || id == OBS_P_DrawTextAtPortXY;
}

/* a replayed primitive's colour as the PC-98 draws it (st's words as placed for DOS) */
static void recolour98(PdosReplaySite *st)
{
    if (g.def->row == 71u && text_prim(st->id) && (st->a[2] == 10 || st->a[2] == 14)) {
        st->a[2] = map98((uint8_t)st->a[2]);         /* Trade: OVL14 0880.. */
    }
    if (g.def->row == 75u && st->id == OBS_P_FillRectLogical && (st->a[4] == 8 || st->a[4] == 11)) {
        st->a[4] = st->a[4] == 8 ? IM98_BAR : IM98_BAR_FILL;   /* the Score's bar and its fill: OVL20 13DA, 13FD */
    }
    switch (st->ra) {
    case 0x10181EC9u:                                /* Attitude's band: OVL14 1802 */
        st->a[4] = IM98_BAND;
        break;
    case 0x10181C4Cu:                                /* the dossier's relations */
        st->a[2] = IM98_RELATION;
        g.pen_colour = (uint8_t)IM98_RELATION;
        break;
    case 0x10181D41u:                                /* the dossier's advances */
        st->a[2] = IM98_ADVANCE;
        break;
    case 0x10181852u:                                /* the dossier's fields: the values' colour code in the text */
    case 0x10181A63u:
    case 0x10181AAFu:
    case 0x10181B11u:
    case 0x10181BA5u:
        g.pen_colour = (uint8_t)(g_field98[0] & 0x0Fu);
        break;
    default:
        break;
    }
}

enum {
    SO_X = 1,                               /* a[0] = v1 */
    SO_Y,                                   /* a[1] = v1 */
    SO_DY,                                  /* a[1] += v1 */
    SO_LINE_X,                              /* a[0] = v1, a[2] = v2 */
    SO_FILL_YH,                             /* a[1] = v1, a[3] = v2 */
    SO_FILL_XW,                             /* a[0] = v1, a[2] = v2 */
    SO_SPRITE,                              /* the unit column, its second v1 from the first; a[1] += v2 */
    SO_ICON_X,                              /* the building column k: v1 + v2 k */
    SO_COLOUR,                              /* a[2] = v1 */
    SO_CIV,                                 /* a[2]: civ + 10h -> DOS [1946h + 2 civ] */
    SO_FRAME_HUMAN,                         /* a[4] = DOS [1946h + 2 human]; R:1D05:0A05's (x, y)..(x + w, y + h) */
    SO_PEN,                                 /* the pen at the text's end, its pen texts in colour v1 (one DOS string) */
    SO_CTEXT_RIGHT,                         /* R:0182:00B3 at (x + v2, v1) in colour 0, then at (x, v1) */
    SO_LABEL_FILL,                          /* R:0D12:71BF's fill in c (inside DrawBeveledLabelBox only) */
    SO_LABEL_LIGHT,                         /* its top and left lines */
    SO_LABEL_DARK,                          /* its bottom and right lines */
    SO_LABEL_TEXT,                          /* its centred text */
    /* ---- extension D7c ---- */
    SO_TEXT_AT,                             /* R:0182:0086 at (v1, y), not centred: its shadow below in 0, the text */
    SO_FRAME_CIV,                           /* R:1D05:0A05(x, y + v1, v2, v3, [1946h + 2 civ]), inclusive */
    SO_XY_COLOUR,                           /* a[0] += v1, a[1] += v2, a[2] = v3 */
    SO_SCORE_ICON,                          /* the Score's wonder icon at DOS's y (pdos_world_score_icon_y) */
    SO_TOP5_ICON,                           /* Top 5's wonder icon at DOS's x (pdos_world_top5_icon_x), or none */
    SO_TOP5_NAME,                           /* Top 5's row name, centred in its owner's colour when its city is known */
    SO_RIGHT_CIV,                           /* x = v1 - the DOS width (R:0182:00EF), colour civ + 10h -> DOS */
    /* ---- extension D7m ---- */
    SO_LINE_END                             /* a[3] = v1, a[4] = v2: the line's lower end and its colour */
};

typedef struct Site {
    uint32_t ra;                            /* the call site of the core's replayed primitive */
    uint8_t op;                             /* SO_* */
    int16_t v1, v2;
} Site;

/* v1, v2: DOS's numbers, or DOS's less the core's (the core's are the literals here) */
static const Site g_sites[] = {
    /* Science, O14:014B (row 72; ShowScienceReport 1018:03F0) */
    {0x1018051Au, SO_FILL_YH, IM_SC_BOX_Y, IM_SC_BOX_H},
    {0x10180548u, SO_Y, IM_SC_BULB_Y, 0},
    {0x101805CDu, SO_CTEXT_RIGHT, IM_SC_LINE_Y, IM_SC_SHADOW_X - IM_SC_LINE_X},
    {0x10180645u, SO_DY, IM_SC_ROWS_Y - 0x30, 0},
    /* Military Status, O14:03AD (row 68; ShowMilitaryReport 1018:067B) */
    {0x10180708u, SO_LINE_X, IM_MI_LINE_X, IM_MI_LINE_R},
    {0x10180732u, SO_SPRITE, 1 << IM_MI_UNIT_SH, 5 - IM_MI_UNIT_DY},
    {0x1018074Du, SO_X, IM_MI_NAME_X, 0},
    {0x10180835u, SO_X, IM_MI_STR_X, 0},
    {0x10180935u, SO_X, IM_MI_PROD_X, 0},
    /* Military Losses, O14:061F (DrawCasualtyReport 1018:09CC) */
    {0x10180A4Du, SO_LINE_X, IM_LO_LINE_X, IM_LO_LINE_R},
    {0x10180A78u, SO_SPRITE, 1 << IM_LO_UNIT_SH, 5 - IM_LO_UNIT_DY},
    {0x10180A95u, SO_X, IM_LO_NAME_X, 0},
    {0x10180B8Au, SO_CIV, 0, 0},            /* O14:078F: another civilization's losses */
    {0x10180BD4u, SO_FRAME_HUMAN, 0, 0},    /* O14:07C3 */
    /* Trade, O14:07F1 (row 71; ShowTradeReport 1018:0BE0) */
    {0x10180DA8u, SO_COLOUR, IM_TR_RIOT_C, 0},
    /* Intelligence, O14:0D43 (row 69; ShowIntelligenceAdvisor 1018:1221) */
    {0x101812F3u, SO_CIV, 0, 0},            /* O14:105C */
    {0x1018147Fu, SO_CIV, 0, 0},            /* O14:0E84 */
    {0x101814EFu, SO_PEN, IM_IN_PEACE_C, 0},   /* the name and the relation, one string */
    {0x10181555u, SO_PEN, IM_IN_WAR_C, 0},
    /* the dossier, O14:1164 (DrawCivDossier 1018:17DB), each line one string */
    {0x10181852u, SO_PEN, IM_DO_LEADER_C, 0},
    {0x10181A63u, SO_PEN, IM_DO_CAPITAL_C, 0},
    {0x10181AAFu, SO_PEN, IM_DO_GOV_C, 0},
    {0x10181B11u, SO_PEN, IM_DO_GOLD_C, 0},
    {0x10181BA5u, SO_PEN, IM_DO_UNITS_C, 0},
    {0x10181C4Cu, SO_PEN, IM_DO_REL_C, 0},
    /* Attitude Survey, O14:15F4 (row 70; ShowAttitudeAdvisor 1018:1D5B) */
    {0x10181E6Cu, SO_X, IM_AT_NAME_X, 0},
    {0x10181EC9u, SO_FILL_XW, IM_AT_BAND_X, IM_AT_BAND_W},
    {0x10181F10u, SO_ICON_X, IM_AT_ICON_X, IM_AT_ICON_DX},
    {0x1018200Eu, SO_X, IM_AT_TOTAL_X, 0},
    /* the INFO buttons: DrawBeveledLabelBox 1030:8C11 against R:0D12:71BF (OB2; O14:0FBE) */
    {0x10308C6Eu, SO_LABEL_FILL, 0, 0},
    {0x10308C8Eu, SO_LABEL_LIGHT, 0, 0},
    {0x10308CAEu, SO_LABEL_LIGHT, 0, 0},
    {0x10308CD5u, SO_LABEL_DARK, 0, 0},
    {0x10308CF9u, SO_LABEL_DARK, 0, 0},
    {0x10308D28u, SO_LABEL_TEXT, 0, 0},
};
#define NSITES ((int)(sizeof g_sites / sizeof g_sites[0]))
static int d7c_place(PdosReplaySite *st, PdosShadow *dst);   /* extension D7c: its own sites */

static const Site *site_of(uint32_t ra)
{
    int i;
    for (i = 0; i < NSITES; i++) {
        if (g_sites[i].ra == ra) {
            return &g_sites[i];
        }
    }
    return NULL;
}

static void fold_text(const char *raw, uint8_t *txt, size_t cap)
{
    (void)pdos_fold((const uint8_t *)raw, strlen(raw), txt, cap);
}

/* the replay's place hook (pdos_replay.h): only the advisors' rows, only on the report port */
static int place(PdosReplaySite *st, PdosShadow *dst, void *ctx)
{
    const Site *si;
    uint8_t txt[TEXT_MAX];
    PdosPort port;
    int ok = 1;
    (void)ctx;
    if (g.def != NULL && (g.def->row == ROW_RATING || g.def->row == ROW_REPLAY) && dst != NULL &&
        (pdos_shadow_ctx(dst) == (void *)&g_mark_port || pdos_shadow_ctx(dst) == (void *)&g_mark_wnd)) {
        g_d.dropped++;                               /* extension D7m: the rating's and the replay's texts (page 0
                                                        holds their DOS screens, drawn by this module) */
        return 0;
    }
    if (g.def == NULL || !g.shown || g.def->row == 67u || dst == NULL ||
        pdos_shadow_ctx(dst) != (void *)&g_mark_port) {
        return 1;                                    /* City Status and everything else: as D7a */
    }
    g.pen_set = 0u;                                  /* a pen lasts from its text to the next primitive */
    si = site_of(st->ra);
    if (si == NULL) {
        return d7c_place(st, dst);                  /* extension D7c */
    }
    if (si->op >= SO_LABEL_FILL && !g.label_open) {
        return 1;
    }
    g_d.placed++;
    switch (si->op) {
    case SO_X:
        st->a[0] = si->v1;
        break;
    case SO_Y:
        st->a[1] = si->v1;
        break;
    case SO_DY:
        st->a[1] = (int16_t)(st->a[1] + si->v1);
        break;
    case SO_LINE_X:
    case SO_FILL_XW:
        st->a[0] = si->v1;
        st->a[2] = si->v2;
        break;
    case SO_FILL_YH:
        st->a[1] = si->v1;
        st->a[3] = si->v2;
        break;
    case SO_SPRITE:
        st->a[0] = (int16_t)(st->a[0] + (si->v1 - 0x16) * ((st->a[0] - 2) / 0x16));   /* the core's (n & 1) * 16h + 2 */
        st->a[1] = (int16_t)(st->a[1] + si->v2);
        break;
    case SO_ICON_X:
        st->a[0] = (int16_t)(si->v1 + si->v2 * ((st->a[0] - 0xDA) / 0x13));   /* the core's D6h + 4 + 13h k */
        break;
    case SO_COLOUR:
        st->a[2] = si->v1;
        break;
    case SO_CIV:
        st->a[2] = civ_of_win(st->a[2]);
        break;
    case SO_FRAME_HUMAN:
        st->a[4] = civ_colour((int16_t)rd16(VA_HUMAN, &ok));
        st->a[2] = (int16_t)(st->a[2] + 1);          /* R:1D05:0A05: (x, y) to (x + w, y + h) inclusive */
        st->a[3] = (int16_t)(st->a[3] + 1);
        break;
    case SO_PEN:
        fold_text(st->text, txt, sizeof txt);
        port = pdos_shadow_port(dst);
        port.font = (uint16_t)(st->font > 0 ? st->font : 1);
        g.pen_x = (int16_t)(st->a[0] + pdos_text_width(&port, txt));
        g.pen_y = st->a[1];
        g.pen_font = (int)port.font;
        g.pen_colour = (uint8_t)si->v1;
        g.pen_multi = 1u;
        g.pen_set = 1u;
        break;
    case SO_CTEXT_RIGHT:
        fold_text(st->text, txt, sizeof txt);
        port = pdos_shadow_port(dst);
        port.font = (uint16_t)(st->font > 0 ? st->font : 1);
        pdos_text_centred(&port, txt, (int16_t)(st->a[0] + si->v2), si->v1, 0u);
        pdos_text_centred(&port, txt, st->a[0], si->v1, (uint16_t)(st->a[2] & 0xFF));
        return 0;                                    /* drawn here: the shadow beside, not below */
    case SO_LABEL_FILL:
        st->a[4] = g.label[0];
        break;
    case SO_LABEL_LIGHT:
        st->a[4] = g.label[1];
        break;
    case SO_LABEL_DARK:
        st->a[4] = g.label[3];
        break;
    case SO_LABEL_TEXT:
        st->a[2] = g.label[5];
        break;
    default:
        break;
    }
    return 1;
}

static int report_place(PdosReplaySite *st, PdosShadow *dst, void *ctx)
{
    int r = place(st, dst, ctx);
    if (r && p98() && g.def != NULL && g.shown && dst != NULL && pdos_shadow_ctx(dst) == (void *)&g_mark_port) {
        recolour98(st);                              /* OPT-GFX-PC98-05 */
    }
    return r;
}

/* ---- R:0D12 on a machine of its own ---- */
#define CITY_SIZES 0x70F3u                  /* the cities' size bytes */
static uint8_t *g_mem;

static int row_hook(DosCpu *c, int kind, uint32_t v)
{
    int *n = (int *)c->ctx;
    if (*n < 6) {                                    /* (port, x, y, w, h, c), (x1, y1, x2, y2, c) four times, (s, x, y, c) */
        g.label[*n] = own_arg(c, v == 0x00000BFAu ? 5u : v == 0x0182000Au ? 4u : 3u);
        (*n)++;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* R:0D12:71BF's colours for a label in c */
static void label_colours(uint8_t colour)
{
    DosCpu c;
    int n = 0;
    unsigned i;
    memset(g.label, 0, sizeof g.label);
    own_cpu(&c, &g_mem, PDOS_RC_DS, 1, row_hook, &n);
    dosc_push(&c, colour);
    for (i = 0u; i < 5u; i++) {
        dosc_push(&c, 0u);
    }
    dosc_enter(&c, 0x0D12u, 0x71BFu, 1);
    (void)rc_row(&c);
}

/* R:0D12:6EDA to 6F09: the pitch of size citizens in w pixels */
static int16_t citizen_pitch(int8_t size, int16_t w)
{
    DosCpu c;
    int n = 0;
    own_cpu(&c, &g_mem, PDOS_RC_DS, 1, row_hook, &n);
    *own_ds(&c, CITY_SIZES) = (uint8_t)size;
    own_fw(&c, 0x0E, w);
    return (int16_t)(own_at(&c, rc_row, 0x0D12u, 0x6EDAu) == DOSC_STOP ? own_fr(&c, -8) : 0);
}

/* a citizen of an Attitude row (DrawCityPeopleRow 1030:830C under ShowAttitudeAdvisor; DOS R:0D12:6ED4,
 * O14:16A5..16C6): the DOS x from the core's sequence, the core's gaps between the groups in the proportion of the two
 * programs' (1030:83AA, R:0D12:6F45; the wider one before the specialists has the same proportion).  Extension
 * D7c: the row's DOS x and y, the core's x and both widths are the caller's (Attitude's, Top 5's) */
static void people(const ObsProbe *p, PdosPort *pp, int16_t dos_x, int16_t win_x, int16_t y, int16_t win_w,
                   int16_t dos_w)
{
    uint16_t h = (uint16_t)arg16(p, 0u);
    int16_t wx = arg16(p, 3u);
    int16_t x;
    int ok = 1;
    if (g.tile_first) {
        uint8_t b = 0u;
        int16_t n;
        (void)g_q.read(at(VA_CITIES, SZ_CITY * (uint32_t)(uint16_t)g.city + OF_CITY_SIZE), &b, 1u);
        n = (int16_t)(int8_t)b;
        g.pw = (int16_t)(n > 0 && 14 * n > win_w ? win_w / n : 14);    /* 1030:8327..8342 */
        g.pd = citizen_pitch((int8_t)b, dos_w);
        x = (int16_t)(dos_x + (wx - win_x) / 2);
        g.tile_first = 0u;
    } else {
        x = (int16_t)(g.dos_prev + g.pd + ROW_GAP(wx - g.win_prev - g.pw));
    }
    g.win_prev = wx;
    g.dos_prev = x;
    (void)pdos_prov_draw(pp, x, y, h);               /* G#32 of DGROUP:6E96's shape (S13) */
    if (p->ra == RA_PEOPLE_UNHAPPY) {
        if (g.unhappy_i == 0) {
            g.overflow = (int16_t)rd16(VA_UNHAPPY_OVERFLOW, &ok);
        }
        if (g.unhappy_i < g.overflow && x >= 0 && y >= 0 && x + IM_MARK_W - 1 <= pp->maxx && y + IM_MARK_H - 1 <= pp->maxy) {
            pdos_recolour(pp, x, y, (uint16_t)IM_MARK_W, (uint16_t)IM_MARK_H, (uint8_t)IM_MARK_OLD,
                          (uint8_t)IM_MARK_NEW);     /* R:0D12:6FC3..6FE5 */
        }
        g.unhappy_i++;
    }
    g_d.citizens++;
}

/* DrawTile on the report port: its copies are dropped until the next probe; the DOS shape is drawn here */
static void tile(const ObsProbe *p)
{
    uint16_t h = (uint16_t)arg16(p, 0u);             /* DrawTile(hTile, port far, x, y, transparent) */
    uint32_t port = arg32(p, 1u);
    int ok = 1;
    PdosShadow *s;
    PdosPort pp;
    if (p->ra == RA_SHAPE_TILE || p->ra == RA_ICON_TILE) {
        return;                                      /* inside a replayed sprite or icon: the replay's bracket */
    }
    if (port == 0u || g.bmp == 0u || rd16(at(port, OF_PORT_BITMAP), &ok) != g.bmp || !ok) {
        return;                                      /* not the report port */
    }
    s = pdos_shadow_get(PDOS_SK_BITMAP, g.bmp, PDOS_RS_DOS, 0);
    if (s == NULL || pdos_shadow_ctx(s) != (void *)&g_mark_port) {
        return;
    }
    g.tile_open = 1u;
    pp = pdos_shadow_port(s);
    if (p->ra == RA_PORTRAIT_TILE) {
        uint8_t t[8];
        int n;
        g.portrait_open = 2u;
        if (g_q.read(VA_ADVISOR_SHAPES, t, sizeof t) == sizeof t) {
            for (n = 0; n < 4; n++) {
                if ((uint16_t)(t[2 * n] | (t[2 * n + 1] << 8)) == h) {
                    const PdosShape *sh = p98() ? pdos_shapes98_base2(PORTRAIT98 + IM_MODERN98 * (pdos_report_modern() != 0) + n)
                                                : NULL;
                    if (sh != NULL) {
                        /* OPT-GFX-PC98-05: OVL14 064F: the BASE2 sprite [C342 + 2n] */
                        (void)pdos_sprite_clipped(&pp, PORTRAIT_X, PORTRAIT_Y, sh);
                    } else {
                        pdos_report_portrait(pdos_ma(), n, &pp, PORTRAIT_X, PORTRAIT_Y);   /* T1: page 2 */
                    }
                    g_d.drawn_portraits++;
                    return;
                }
            }
        }
        g_d.tile_unknown++;
        return;
    }
    if (g.def->row == 70u && (p->ra == RA_PEOPLE_HAPPY || p->ra == RA_PEOPLE_CONTENT || p->ra == RA_PEOPLE_UNHAPPY ||
                              p->ra == RA_PEOPLE_SPECIAL)) {
        int16_t st = (int16_t)((IM_AT_STEP * (g.rows - 1)) & IM_AT_MASK);   /* rowStagger & 7, 1018:1E7A; O14:16A5 */
        people(p, &pp, (int16_t)(IM_AT_ROW_X + st), (int16_t)(0x64 + st), (int16_t)(g.row_y - IM_AT_ROW_DY), 0xC6,
               IM_AT_ROW_W);
        return;
    }
    /* ---- extension D7c ---- */
    if (g.def->row == ROW_TOP5 && (p->ra == RA_PEOPLE_HAPPY || p->ra == RA_PEOPLE_CONTENT ||
                                   p->ra == RA_PEOPLE_UNHAPPY || p->ra == RA_PEOPLE_SPECIAL)) {
        /* O3:0BA5..0BC0: R:0D12:6ED4; the core's DrawCityPeopleRow(city, 18h,
           (y + 10) * 16 / 10, specialists, FAh) at 1080:0C3A */
        people(p, &pp, IM_T5_ROW_X, 0x18, (int16_t)(g.row_y + IM_T5_ROW_DY), 0xFA, IM_T5_ROW_W);
        return;
    }
    if (g.pal_open && p->ra == RA_PALACE_TILE) {
        int16_t x = arg16(p, 3u);                    /* 1088:1D1A: slot i at x + 14 i */
        int slot = (x - g.pal_x) / 14;
        if (x >= g.pal_x && slot < 9) {
            g.pal_h[slot] = h;
        }
        return;
    }
    if (g.def->row == ROW_WORLD) {
        return;                                      /* DrawMapTile's tiles: the DOS map is drawn whole (world_map) */
    }
    /* ---- end of extension D7c ---- */
    g_d.tile_unknown++;                              /* dropped, not drawn */
}

/* the advisors' entries (inside a report of the table) */
static void d7b_enter(const ObsProbe *p)
{
    switch (p->id) {
    case OBS_P_DrawCasualtyReport:
        if (g.def->row == 68u && g.shown) {
            g.bg = (uint8_t)IM_BG_LOSS;              /* O14:0626; the core's
                                                        DrawReportHeader(..., 4) at 1018:09ED */
        }
        break;
    case OBS_P_PollMouseClick:
        if (p->ra == RA_INFO_POLL && g.shown && !g.nest && !g.info_wait) {
            g.info_wait = 1u;                        /* O14:1079: R:01A8:0250, the wait of O14:107E..10B8 */
            g_d.info_waits++;
        }
        break;
    case OBS_P_CloseReportScreen:
        g.info_wait = 0u;
        break;
    case OBS_P_DrawBeveledLabelBox:
        if (g.shown) {
            g.label_open = 1u;                       /* (l, t, r, b, label far, colour) */
            label_colours(civ_of_win(arg16(p, 6u))); /* O14:0FC6..0FCB: [1946h + 2 civ] */
        }
        break;
    case OBS_P_AnimatePaletteFromGrPort:
        if (p->ra == RA_PORTRAIT_PAL && g.shown) {
            g.portrait_open = 1u;                    /* DrawAdvisorPortrait's panel: no DOS counterpart */
        }
        break;
    case OBS_P_DrawTile:
        if (g.shown) {
            tile(p);
        }
        break;
    default:
        break;
    }
}
/* ---- end of extension D7b ---- */

/* ---- extension D7c: the World reports and the historian ----------------------------------------------------------
 * The bodies are the core's primitives drawn by the replay on D7a's frame, placed by the call site where the O12, O3
 * and O20 listings draw them elsewhere or in other colours (the site table); Top 5's citizens are R:0D12:6ED4's, as
 * Attitude's; the World Map is drawn whole in its DOS form (pdos_scn_world.h) after the window's fill, the core's map
 * drawing and copies dropped; the historian's mini palace is R:0238:14A3's at DOS's place with the core's slot
 * tiles; Wonders with no wonder built is quiet (no N frame, as O12:080D draws nothing). */

/* the ProcessCity(city, -1) calls inside these reports (computations: DOS R:0D12:0045(city, -1) at O3:0B9D, O20:0E63,
 * O12:0E6B): row 97's readiness held, as City Status's */
static int d7c_hold_ra(uint32_t ra)
{
    return ra == RA_T5_PROCESS || ra == RA_SC_PROCESS || ra == RA_HI_PROCESS || ra == RA_DE_PROCESS;
}

/* an event of the report's own surfaces (mark) this module drops: a quiet report's; the World Map's port (draw and
 * copy) and window (copy); the historian's DrawMiniPalace ground line (draw) */
static int d7c_drop(const void *mark, int copy)
{
    int port = mark == (const void *)&g_mark_port;
    if (g.def == NULL || (!port && mark != (const void *)&g_mark_wnd)) {
        return 0;
    }
    if (g.quiet) {
        return 1;
    }
    if (g.def->row == ROW_WORLD) {
        return copy || port;
    }
    return port && g.pal_open && !copy;
}

static uint16_t civ_colour16(int civ)
{
    /* OPT-GFX-PC98-05: the PC-98's World Map maps the civilization's colour twice, D:1AE2[D:1A2A[civ]] (OVL13
       1000:0000) */
    return p98() && civ >= 0 && civ <= 7 ? map98(civ_colour(civ)) : civ_colour(civ);
}

static PdosShadow *report_port(void)
{
    PdosShadow *s = g.bmp != 0u ? pdos_shadow_find(PDOS_SK_BITMAP, g.bmp, PDOS_RS_DOS) : NULL;
    return (s != NULL && pdos_shadow_ctx(s) == (void *)&g_mark_port) ? s : NULL;
}

/* O12:0000(1): the DOS World Map into the window's shadow (then page 0), from the core's state at this point */
static void world_map(uint64_t t_us)
{
    static PdosWorldState st;
    PdosShadow *s = pdos_shadow_find(PDOS_SK_WINDOW, g.wnd, PDOS_RS_DOS);
    const PdosPort *p2 = pdos_mach_port(pdos_ma(), 2);
    PdosPort wp;
    int n;
    if (!pdos_world_read(&st, g_q.read, civ_colour16)) {
        g_d.world_unread++;
        return;
    }
    if (s != NULL && pdos_shadow_ctx(s) == (void *)&g_mark_wnd) {
        wp = pdos_shadow_port(s);
        n = p98() && wp.k == 2u ? pdos_world_draw98(&st, &wp) : pdos_world_draw(&st, p2, &wp);   /* OPT-GFX-PC98-05 */
        show(s, 0, 0, pdos_shadow_surf(s)->w, pdos_shadow_surf(s)->h);
    } else {
        PdosPort *p0 = pdos_mach_port(pdos_mn(), 0);
        if (p0 == NULL) {
            return;
        }
        n = p98() && p0->k == 2u ? pdos_world_draw98(&st, p0) : pdos_world_draw(&st, p2, p0);
        pdos_compose_note_n_drawn();
    }
    g_d.world_maps++;
    g_d.world_squares += (uint32_t)n;
    log_step("report_world", "O12:0000", (int32_t)n, t_us);
}

/* the historian's mini palace at DrawMiniPalace's exit: R:0238:14A3(civ, size, x, y) with the core's slots */
static void palace(void)
{
    PdosShadow *s = report_port();
    PdosPort pp;
    int16_t line;
    g.pal_open = 0u;
    if (s == NULL) {
        return;
    }
    line = (int16_t)(pdos_logical_of_device(g.pal_y) + 4);   /* 1188:118B: the device y (lineY - 4) * 16 / 10 */
    pp = pdos_shadow_port(s);
    (void)pdos_world_palace(&pp, HISTORIAN_PALACE_X, (int16_t)(line - IM_HI_PALACE_DY), g.pal_h);
    g_d.palaces++;
}

/* Top 5's row name, its city now known (ProcessCity at 1080:0BE8): R:0182:00B3 in [1946h + 2 owner] (O3:0B72..0B8E) */
static void top5_name(void)
{
    PdosShadow *s = report_port();
    uint8_t txt[TEXT_MAX];
    uint8_t b = 0u;
    PdosPort port;
    if (!g.t5_set || s == NULL) {
        g.t5_set = 0u;
        return;
    }
    (void)g_q.read(at(VA_CITIES, SZ_CITY * (uint32_t)(uint16_t)g.city + OF_CITY_OWNER), &b, 1u);
    fold_text(g.t5_text, txt, sizeof txt);
    port = pdos_shadow_port(s);
    port.font = (uint16_t)g.t5_font;
    pdos_text_centred(&port, txt, g.t5_x, g.t5_y, civ_colour((int8_t)b));
    g.t5_set = 0u;
    g_d.names++;
}

/* the call sites (D7b's Site, with a third value) */
typedef struct SiteC {
    uint32_t ra;
    uint8_t op;                             /* SO_TEXT_AT .. SO_RIGHT_CIV, or D7b's SO_DY */
    int16_t v1, v2, v3;
} SiteC;

/* the Score's wonder lines: below the citizens (O20:0EFC; the core's 12h, 1040:1513) and above the next line (O20:1053;
 * the core's 0Ch, 1040:16CC) */
#define SCORE_TOP (IM_SC_WONDERS_DY - 0x12)
#define SCORE_END (SCORE_TOP + IM_SC_NEXT_DY - 0x0C)
static const SiteC g_sites_c[] = {
    /* Wonders of the World, O12:080D (row 73; ShowWondersOfTheWorld 1188:0B3E) */
    {0x11880C16u, SO_TEXT_AT, IM_WO_TITLE_X, 0, 0},
    {0x11880D2Du, SO_FRAME_CIV, 2, IM_WO_FRAME_W, IM_WO_FRAME_H},      /* the core's frame begins at y - 2 */
    {0x11880D46u, SO_DY, IM_WO_ICON_DY - 1, 0, 0},                     /* the core's icon is at y + 1 */
    /* Top 5 Cities, O3:09AC (row 74; ShowTopFiveCities 1080:099B) */
    {0x10800AFCu, SO_TEXT_AT, IM_T5_TITLE_X, 0, 0},
    {RA_T5_NAME, SO_TOP5_NAME, 0, 0, 0},    /* O3:0B72..0B8E */
    {0x10800C2Au, SO_TOP5_ICON, 0, 0, 0},   /* O3:0BA5..0C1A */
    {0x10800C99u, SO_FRAME_CIV, 1, IM_T5_FRAME_W, IM_T5_FRAME_H},      /* the core's y - 1 */
    /* Civilization Score, O20:0CA9 (row 75; ShowCivilizationScore 1040:1137) */
    {0x104016C9u, SO_DY, SCORE_TOP, 0, 0},  /* O20:1032: the achievements line */
    {0x104015F6u, SO_SCORE_ICON, 0, 0, 0},  /* O20:0F80..0F8C */
    {0x1040161Bu, SO_XY_COLOUR, IM_SC_NAME_DX - 0x18, SCORE_TOP, IM_SC_NAME_C},    /* the core's x + 18h */
    {0x104017E4u, SO_DY, SCORE_END, 0, 0},  /* O20:10FD: the SpaceShip line */
    {0x10401990u, SO_DY, SCORE_END, 0, 0},  /* O20:124E: the pollution, peace and future tech line */
    {0x10401A8Eu, SO_DY, SCORE_END, 0, 0},  /* O20:1319: the total */
    /* Demographics, O12:0D6D (row 77; ShowDemographicsReport 1188:123A, DrawDemographicsRank 1188:220A) */
    {0x1188245Au, SO_RIGHT_CIV, IM_DE_RIGHT, 0, 0},
    /* the historian, O12:09E2 (row 123; ShowHistorianReport 1188:0DB8) */
    {0x118811D3u, SO_FRAME_CIV, 2, IM_HI_FRAME_W, IM_HI_FRAME_H},      /* the core's y - 2 */
    /* ---- extension D7m: the power graph, O12:0573 (row 122; ShowPowerGraph 1188:07AD); the years (1188:08C2) are
       DOS's and stay ---- */
    {0x11880801u, SO_FRAME_CIV, 0, IM_GR_FRAME_W, IM_GR_FRAME_H},
    {0x11880844u, SO_LINE_END, IM_GR_LINE_B, 0, 0},
    {0x1188094Eu, SO_CIV, 0, 0, 0},         /* O12:06EF: the name */
    {0x118809C8u, SO_TEXT_AT, IM_GR_TITLE_X, 0, 0},
};
#define NSITES_C ((int)(sizeof g_sites_c / sizeof g_sites_c[0]))

/* 1321:00AA at DOS's (x, y): the text twice, one PC-98 pixel apart, in the two colours the program has in play */
typedef struct Shadow98 {
    const PdosPort *p;
    const uint8_t *s;
} Shadow98;

static int shadow98_hook(DosCpu *c, int kind, uint32_t v)
{
    const Shadow98 *h = (const Shadow98 *)c->ctx;
    if (v == 0x03210078u) {                          /* (s, x, y, c) */
        int16_t qx;
        int16_t qy;
        PdosPort q = pdos_p98_at(h->p, own_arg(c, 1u), own_arg(c, 2u), &qx, &qy);
        (void)pdos_text_t(&q, h->s, qx, qy, (uint16_t)own_arg(c, 3u));
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void text_shadow98(const PdosPort *p, const uint8_t *s, int16_t x, int16_t y)
{
    DosCpu c;
    Shadow98 h;
    h.p = p;
    h.s = s;
    own_cpu(&c, &g_mem, PDOS_RC_DS, 1, shadow98_hook, &h);
    own_w(&c, 0x9CF2u, IM98_SHADOW);                 /* the shadow's and the text's colour as play sets them */
    own_w(&c, 0xBBF0u, IM98_TEXT);
    dosc_push(&c, 0u);
    dosc_push(&c, (uint16_t)(2 * y));
    dosc_push(&c, (uint16_t)(2 * x));
    dosc_push(&c, 0u);
    dosc_enter(&c, 0x0321u, 0x00AAu, 1);
    (void)rc_shadow98(&c);
}

/* the replay's place hook for these rows' sites (report_place: a site not in D7b's table) */
static int d7c_place(PdosReplaySite *st, PdosShadow *dst)
{
    uint8_t txt[TEXT_MAX];
    PdosPort port;
    int ok = 1;
    const SiteC *si = NULL;
    int i;
    for (i = 0; i < NSITES_C && si == NULL; i++) {
        if (g_sites_c[i].ra == st->ra) {
            si = &g_sites_c[i];
        }
    }
    if (si == NULL) {
        return 1;
    }
    g_d.placed++;
    switch (si->op) {
    case SO_DY:
        st->a[1] = (int16_t)(st->a[1] + si->v1);
        return 1;
    case SO_TEXT_AT:
        fold_text(st->text, txt, sizeof txt);
        port = pdos_shadow_port(dst);
        port.font = (uint16_t)(st->font > 0 ? st->font : 1);
        if (p98() && port.k == 2u) {
            text_shadow98(&port, txt, si->v1, st->a[1]);   /* OPT-GFX-PC98-05 */
            return 0;
        }
        pdos_text_shadow(&port, txt, si->v1, st->a[1], (uint16_t)(st->a[2] & 0xFF));   /* R:0182:0086 */
        return 0;                                    /* drawn here: left-aligned, not centred */
    case SO_FRAME_CIV:
        st->a[1] = (int16_t)(st->a[1] + si->v1);
        st->a[2] = (int16_t)(si->v2 + 1);            /* R:1D05:0A05: (x, y) to (x + w, y + h) inclusive */
        st->a[3] = (int16_t)(si->v3 + 1);
        st->a[4] = civ_of_win(st->a[4]);
        return 1;
    case SO_XY_COLOUR:
        st->a[0] = (int16_t)(st->a[0] + si->v1);
        st->a[1] = (int16_t)(st->a[1] + si->v2);
        st->a[2] = si->v3;
        return 1;
    case SO_SCORE_ICON:
        st->a[1] = pdos_world_score_icon_y(st->a[1], (int16_t)rd16(VA_SCORE_SPACING, &ok));
        return 1;
    case SO_TOP5_ICON: {
        uint8_t b = 0u;
        int16_t x;
        (void)g_q.read(at(VA_CITIES, SZ_CITY * (uint32_t)(uint16_t)g.city + OF_CITY_SIZE), &b, 1u);
        x = pdos_world_top5_icon_x((int8_t)b, (0x119 - st->a[0]) / 0x18);   /* the core's x 119h - 18h j (1080:0BF0..
                                                                                0C2D) */
        if (x < 0) {
            return 0;                                /* O3:0BFA..0BFF: not drawn */
        }
        st->a[0] = x;
        return 1;
    }
    case SO_TOP5_NAME: {
        size_t n = strlen(st->text);
        n = n < sizeof g.t5_text - 1u ? n : sizeof g.t5_text - 1u;
        memcpy(g.t5_text, st->text, n);
        g.t5_text[n] = '\0';
        g.t5_x = st->a[0];
        g.t5_y = st->a[1];
        g.t5_font = st->font > 0 ? st->font : 1;
        g.t5_set = 1u;
        return 0;                                    /* drawn at its city's ProcessCity (top5_name) */
    }
    case SO_RIGHT_CIV:
        fold_text(st->text, txt, sizeof txt);
        port = pdos_shadow_port(dst);
        port.font = (uint16_t)(st->font > 0 ? st->font : 1);
        st->a[0] = (int16_t)(si->v1 - pdos_text_width(&port, txt));
        st->a[2] = civ_of_win(st->a[2]);
        return 1;
    /* ---- extension D7m ---- */
    case SO_CIV:
        st->a[2] = civ_of_win(st->a[2]);             /* TEXT a[2]: civ + 10h -> DOS [1946h + 2 civ] */
        return 1;
    case SO_LINE_END:
        st->a[3] = si->v1;                           /* LINE a[3] = y2, a[4] = colour */
        st->a[4] = si->v2;
        return 1;
    default:
        return 1;
    }
}

/* the entries inside a report of the table */
static void d7c_enter(const ObsProbe *p)
{
    switch (p->id) {
    case OBS_P_DrawMiniPalace:
        if (g.shown && g.def->row == ROW_HISTORIAN) {
            g.pal_open = 1u;                         /* DrawMiniPalace(civ, count, x, y) at 1188:11B3 */
            g.pal_x = arg16(p, 2u);
            g.pal_y = arg16(p, 3u);
            memset(g.pal_h, 0, sizeof g.pal_h);
        }
        break;
    case OBS_P_DrawCenteredScreenText:
        if (p->ra == RA_T5_NAME && g.shown) {
            g.row_y = (int16_t)(arg16(p, 3u) - 3);   /* (text far, x, y, colour): Top 5's row at y + 3 */
        }
        break;
    case OBS_P_ProcessCity:
        if (p->ra == RA_T5_PROCESS && g.shown) {
            g.city = arg16(p, 0u);                   /* the row's city: its citizens, icons and name colour */
            g.tile_first = 1u;
            g.unhappy_i = 0;
            top5_name();
        }
        break;
    default:
        break;
    }
}
/* ---- end of extension D7c ---- */

/* ---- extension D7m: the end of the game -------------------------------------------------------------------------
 * The power graph is D7a's frame with the core's primitives placed by the site table (above) and the DOS polylines
 * drawn into the port's shadow at CloseReportScreen's entry, before its copy (the core's MoveTo/LineTo lines dropped).
 * The rating and the replay have no OpenBlankReportScreen: their N view begins at their dialog 148's GR_DialogOpen and
 * page 0 holds their DOS screens, drawn here (pdos_scn_end.h); every event and replayed primitive on their window and
 * port is dropped.  The replay's view ends at its window's destruction (CloseReplayWindow) and begins again at the
 * next GR_DialogOpen of RunReplayMenu's loop (the question in between is D5b's R box over the A frame); its mode 4 is
 * quiet.  Its map is drawn at PlayReplay's entry, the bar at each ShowReplayLine's entry, the territory of a city event
 * (types 1 and 9) at the first CopyPortToWindow of RedrawReplayTerritory (the core's city table then updated, as DOS's
 * at O9:0AC8), the event's place in the log followed through PlayReplay's PollMouseClick after each event. */

/* an event of the report's own surfaces (mark) this module drops: everything of the rating and the replay (page 0
 * holds their DOS screens); the power graph's lines on its port (MoveTo/LineTo at 1188:0A7F..0AED: the DOS polylines
 * are drawn at CloseReportScreen's entry) */
static int d7m_drop(const void *mark, uint16_t op, int copy)
{
    int port = mark == (const void *)&g_mark_port;
    if (g.def == NULL || (!port && mark != (const void *)&g_mark_wnd)) {
        return 0;
    }
    if (g.def->row == ROW_RATING || g.def->row == ROW_REPLAY || g.def->row == ROW_CONQ) {
        return 1;                                    /* extension D7n: and the conqueror ending's */
    }
    return g.def->row == ROW_GRAPH && port && !copy && (op == OBS_OP_LINE || op == OBS_OP_POLYLINE);
}

/* the N view of the rating and the replay at their GR_DialogOpen's entry (begin's page-0 part: the play palette, the
 * fill in the DOS background, the rows ready) */
static void d7m_begin(const ObsProbe *p)
{
    PdosPort *p0 = pdos_mach_port(pdos_mn(), 0);
    g.bg = (uint8_t)g.def->bg;
    g.opening = 1u;
    if (g.shown || g.quiet) {
        return;
    }
    if (pdos_fx_return_active()) {
        pdos_fx_return_abandon(&pdos_ma()->dac, p->t_us);   /* the Score's R:0238:1B44 fade before the rating (C.9) */
    }
    pdos_dac_copy_range(&pdos_mn()->dac, &pdos_ma()->dac, 0, 255);   /* PDOS_PAL_KEEP: R:0238:08A0 loads none */
    if (p0 != NULL) {
        pdos_fill_rect(p0, 0, 0, PDOS_N_W, PDOS_N_H, g.bg);
    }
    g.ready25 = (uint8_t)pdos_scene_is_ready(ROW_PICTURE);
    g.shown = 1u;
    set_rows(1);
    pdos_compose_note_n_drawn();
    g_d.opens++;
    log_step("report", g.def->dos, (int32_t)g.def->row, p->t_us);
}

/* the replay's view ends (its window destroyed): the rows, the exit kind; the def stays for RunReplayMenu's loop */
static void d7m_view_end(uint64_t t_us)
{
    const ReportDef *d = g.def;
    if (d == NULL) {
        return;
    }
    if (g.shown) {
        set_rows(0);
        pdos_fx_exit_set(g.exit_kind);               /* O9:0877: R:0866:25D7, no fade */
        g_d.ends++;
        log_step("report_end", "O9:0877", (int32_t)g.exit_kind, t_us);
    }
    memset(&g, 0, sizeof g);
    g.def = d;
    g.hold97 = -1;
    g.exit_kind = d->exit_kind;
    g.rank = -1;
}

/* the opener's entry: the rating's rank (O3:0663..06B8, the core's 1080:0711..075F) from its arguments */
static void d7m_opened(const ObsProbe *p)
{
    int ok = 1;
    g.rank = -1;
    if (g.def->row == ROW_RATING) {
        g.score = arg16(p, 1u);                      /* ShowCivilizationRatingRanking(fallbackRank, score) */
        g.rank = pdos_rating_rank(arg16(p, 0u), g.score, (int16_t)rd16(VA_DIFFICULTY, &ok), &g.pct);
    }
}

static uint16_t civ_colour_u16(int civ)
{
    return civ_colour(civ);
}

/* the power graph's polylines into the port's shadow (CloseReportScreen's entry: its copy shows them) */
static void graph(uint64_t t_us)
{
    static PdosGraphState st;
    PdosShadow *s = report_port();
    PdosPort pp;
    int n;
    if (s == NULL || !pdos_graph_read(&st, g_q.read, civ_colour_u16)) {
        g_d.end_unread++;
        return;
    }
    pp = pdos_shadow_port(s);
    n = pdos_graph_lines(&st, &pp);
    g_d.graphs++;
    g_d.graph_segments += (uint32_t)n;
    log_step("report_graph", "O12:0733", (int32_t)n, t_us);
}

/* the rating's screen on page 0 (its GR_DialogOpen's entry) */
static void rating(uint64_t t_us)
{
    static PdosRatingText txt;
    PdosPort *p0 = pdos_mach_port(pdos_mn(), 0);
    PdosRand r;
    uint32_t ordinal = pdos_fx_start(EFFECT_BORDER);    /* RV2-18: a probe step */
    if (p0 == NULL) {
        return;
    }
    if (!p98()) {
        (void)pdos_report_portraits();               /* at use: the government's portraits on page 2 (D7a); the
                                                        PC-98's ladder has none (OPT-GFX-PC98-06) */
    }
    if (!pdos_rating_read(&txt, g_q.read)) {
        g_d.end_unread++;                            /* the texts that were not read stay empty */
    }
    pdos_fx_rand(&r, EFFECT_BORDER, ordinal);
    pdos_rating_draw(pdos_ma(), p0, &r, &txt, g.rank, g.score, g.pct);
    pdos_compose_note_n_drawn();
    g_d.ratings++;
    log_step("report_rating", "O3:065D", (int32_t)g.rank, t_us);
}

/* the replay's map and log at PlayReplay's entry */
static void replay_map(uint64_t t_us)
{
    PdosPort *p0 = pdos_mach_port(pdos_mn(), 0);
    int ok = 1;
    int16_t n = (int16_t)rd16(VA_REPLAY_LEN, &ok);
    PdosPort pp;
    int land;
    g.log_len = (int16_t)(!ok || n < 0 ? 0 : (n > PDOS_REPLAY_LOG ? PDOS_REPLAY_LOG : n));
    if (g.log_len > 0 && g_q.read(VA_REPLAY_LOG, g_rlog, (uint32_t)g.log_len) != (uint32_t)g.log_len) {
        g.log_len = 0;
        g_d.end_unread++;
    }
    g.log_at = 0;
    g.log_next = (int16_t)pdos_replay_event(g_rlog, g.log_len, 0, &g.ev);
    if (g.log_next < 0) {
        g.log_at = -1;
    }
    g.region_done = 0u;
    if (p0 == NULL || !pdos_replay_map_read(&g_rmap, g_q.read)) {
        g_d.end_unread++;
        return;
    }
    pp = *p0;
    land = pdos_replay_map_draw(&g_rmap, &pp);
    g.replay_map = 1u;
    pdos_compose_note_n_drawn();
    g_d.replays++;
    log_step("report_replay", "O9:0113", (int32_t)land, t_us);
}

/* an event's bar at ShowReplayLine's entry (the core's line in g_messageText) */
static void replay_line(void)
{
    char text[PDOS_REPLAY_TEXT];
    PdosPort *p0 = pdos_mach_port(pdos_mn(), 0);
    PdosPort pp;
    int ok = 1;
    int16_t civ = (int16_t)rd16(VA_REPLAY_CIV, &ok);
    int16_t human = (int16_t)rd16(VA_HUMAN, &ok);
    if (p0 == NULL || !ok) {
        g_d.end_unread++;
        return;
    }
    rd_text(VA_MESSAGE, text, sizeof text);
    pp = *p0;
    pp.font = (uint16_t)REPLAY_FONT;
    pdos_replay_bar(&pp, text, civ == human);
    pdos_compose_note_n_drawn();
    g_d.replay_lines++;
}

/* the territory of the current city event (O9:0AC8), once */
static void replay_region(void)
{
    static PdosReplayCities c;
    uint8_t colour[8];
    PdosPort *p0 = pdos_mach_port(pdos_mn(), 0);
    PdosPort pp;
    int i, n;
    if (g.log_at < 0 || g.region_done || !g.replay_map || (g.ev.type != 1u && g.ev.type != 9u) || p0 == NULL) {
        return;
    }
    g.region_done = 1u;
    if (!pdos_replay_cities_read(&c, g_q.read)) {
        g_d.end_unread++;
        return;
    }
    for (i = 0; i < 8; i++) {
        colour[i] = civ_colour(i);
    }
    pp = *p0;
    n = pdos_replay_territory(&g_rmap, &c, colour, (int16_t)g.ev.x, (int16_t)g.ev.y, &pp);
    pdos_compose_note_n_drawn();
    g_d.replay_regions++;
    g_d.replay_squares += (uint32_t)n;
}

/* the replay question (ChooseReplayModeAndOpenWindow's ShowTextDialog): the core's words against DOS's DGROUP:3FB0
 * (D5b's R box shows the core's; the check says whether they are DOS's) */
static void replay_menu(const ObsProbe *p)
{
    char core[TEXT_MAX];
    const uint8_t *dos;
    uint32_t len = 0u;
    if (pdos_assets_status() != PDOS_OK) {
        return;
    }
    dos = pdos_table_str(PDOS_T_REPLAY_MENU, 0u, &len);
    rd_text(arg32(p, 0u), core, sizeof core);
    if (dos != NULL && pdos_replay_menu_same(core, dos, len)) {
        g_d.menu_same++;
    } else {
        g_d.menu_differs++;
    }
}

/* the entries inside a D7m scene */
static void d7m_enter(const ObsProbe *p)
{
    int ok = 1;
    switch (p->id) {
    case OBS_P_GR_DialogOpen:
        if (g.def->row == ROW_RATING && p->ra == RA_RATING_DLG && g.rank >= 0) {
            d7m_begin(p);
            if (g.shown) {
                rating(p->t_us);
            }
        } else if (g.def->row == ROW_REPLAY && p->ra == RA_REPLAY_DLG) {
            int16_t mode = (int16_t)rd16(VA_REPLAY_MODE, &ok);
            if (ok && mode == REPLAY_QUIET && !g.shown) {
                g.quiet = 1u;                        /* O9:0111, 08A9, 0AD0: mode 4 draws nothing (the A frame stays) */
                g.opening = 1u;
                g_d.quiets++;
                log_step("report_quiet", g.def->dos, (int32_t)g.def->row, p->t_us);
            } else if (ok && mode == REPLAY_FILE && !g.shown) {
                /* mode 3: the core asks for the file's name (ShowSaveFileDialog, row 125) with its window open; the
                   view, and I-report, wait for PlayReplay (DOS draws its map after creating the file, O9:0085) */
                g.defer = 1u;
                g.opening = 1u;
                log_step("report_defer", g.def->dos, (int32_t)g.def->row, p->t_us);
            } else {
                d7m_begin(p);
            }
        }
        break;
    case OBS_P_CloseReportScreen:
        if (g.def->row == ROW_GRAPH && g.shown) {
            graph(p->t_us);
        }
        break;
    case OBS_P_PlayReplay:
        if (g.def->row == ROW_REPLAY && g.defer && !g.shown) {
            g.defer = 0u;
            d7m_begin(p);                            /* mode 3's view from here */
            g.opening = 0u;                          /* its window is known (GR_DialogOpen's exit) */
        }
        if (g.def->row == ROW_REPLAY && g.shown) {
            replay_map(p->t_us);
        }
        break;
    case OBS_P_ShowReplayLine:
        if (g.def->row == ROW_REPLAY && g.shown && g.replay_map) {
            replay_line();
        }
        break;
    case OBS_P_CopyPortToWindow:
        if (g.def->row == ROW_REPLAY && g.shown && p->ra == RA_REPLAY_SQUARE) {
            replay_region();
        }
        break;
    case OBS_P_PollMouseClick:
        if (g.def->row == ROW_REPLAY && g.shown && p->ra == RA_REPLAY_POLL && g.log_at >= 0) {
            replay_region();                         /* an event whose RedrawReplayTerritory copied nothing */
            g.log_at = g.log_next;                   /* the next event (1180:0DC8: one poll after each) */
            g.log_next = (int16_t)pdos_replay_event(g_rlog, g.log_len, g.log_at, &g.ev);
            if (g.log_next < 0) {
                g.log_at = -1;
            }
            g.region_done = 0u;
        }
        break;
    case OBS_P_ShowTextDialog:
        if (g.def->row == ROW_REPLAY && p->ra == RA_REPLAY_ASK) {
            replay_menu(p);
        }
        break;
    default:
        break;
    }
}

/* L26 (R:0238:08A0 loads no palette): the Hall of Fame after the game shows in the play palette that the Score's
 * R:0238:1B44 restored (O20:13EB); the N machine takes it at InsertHallOfFameEntry's entry (a fade still running is
 * completed first, C.9) */
static void fame_palette(uint64_t t_us)
{
    if (pdos_fx_return_active()) {
        pdos_fx_return_abandon(&pdos_ma()->dac, t_us);
    }
    pdos_dac_copy_range(&pdos_mn()->dac, &pdos_ma()->dac, 0, 255);
    g_d.fame_palettes++;
}
/* ---- end of extension D7m ---- */

/* ---- extension D7n: the conqueror ending -------------------------------------------------------------------------
 * ShowConquerorEnding's view begins at its dialog 148's GR_DialogOpen (page 0 filled 0 in the play palette, the rows
 * ready, as D7m's rating); every event and replayed primitive on its window and its port is dropped, and the bitmaps
 * the scene makes (the background with its head sheet, the leader's ports and tiles) are declined.  Each
 * ShowConqueredCivLeader entry starts O9:0F79 on the timeline g_tc: its fades and its dissolve are TX (DOS's frames);
 * its waits are the core's (TC): the core's caption strip (CopyPortToWindow 1180:1EB6) releases the lines, the strip
 * to page 1 and the lower mouth (O9:135F's 240 frames), the core's whole background (1180:1FA0) the dissolve (O9:14E9's
 * 60 frames).  A leader's entry or the final strip completes a tail still running (pdos_tl_finish).  The final strip
 * (CopyPortToWindow 1180:175F) draws O9:0E5B..0F32's panel and lines; the window's destruction ends the view with
 * R:0238:1B44 (O9:0F6A).  The lines are the core's (the same words: DGROUP:40E0, 40F7, 413E..4157 and the strcpy that
 * loses "the " (O9:141F..1441, the core's 1180:1E3E..1E59) alike). */
#define CONQ_MADE_BYTES 8192                /* one bit per bitmap handle */
enum { CW_NONE = 0, CW_TEXT, CW_WHOLE, CW_FADE98 };      /* what the routine waits for, when not for the timeline */
static struct {
    uint8_t open;                           /* the view shows (row 114) */
    PdosConq cq;                            /* DOS's trophies (DGROUP:B1D4, es:[642C]:37C4) */
    PdosConqPics pics;                      /* the leader's pictures */
    int16_t portrait;                       /* the leader's KING picture, -1 none */
    uint8_t text;                           /* the core's caption strip shown (the first wait's end) */
    uint8_t whole;                          /* the core's whole background shown (the second wait's end) */
    char line1[CONQ_TEXT], line2[CONQ_TEXT];   /* the leader's lines */
    char hails[CONQ_TEXT], name[CONQ_TEXT];    /* the final lines */
    uint8_t made[CONQ_MADE_BYTES];          /* the bitmaps made while the view shows */
    /* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.19): the PC-98 driver's leader */
    int16_t victim;                         /* the leader's civilization (D:40C8's index) */
    uint8_t slam98;                         /* SLAM1 on page 2 ([40C6]: once a run there, once an ending here) */
    uint8_t slam2_ok;                       /* slam2_98 opened */
    PdosP98Spc slam2_98;
    uint8_t pal98[16][3];                   /* BEF6: SLAM1's palette, entry 15 white */
    uint8_t f98_out, f98_pass;              /* root 1000:06A6's fade in progress */
    uint8_t f98_cur[16][3], f98_err[16][3], f98_pal[16][3];
    /* the leader's routine: its registers between two waits (its memory: CONQ_DS, CONQ_ES) */
    DosCpu vm86;
    uint8_t wait;
} gn;
static PdosTl g_tc;
static PdosTlSession g_tcs;
static uint8_t (*g_u8)(int table, uint32_t i);

static uint8_t def_u8(int table, uint32_t i)
{
    return pdos_assets_status() == PDOS_OK ? pdos_table_u8(table, i) : 0u;
}

void pdos_report_set_u8(uint8_t (*u8)(int table, uint32_t i))
{
    g_u8 = u8 != NULL ? u8 : def_u8;
}

static int d7n_declined(uint8_t kind, uint16_t key)
{
    return gn.open && kind == PDOS_SK_BITMAP && (gn.made[key >> 3] & (uint8_t)(1u << (key & 7u))) != 0u;
}

static void d7n_event(const ObsEvent *e)
{
    uint16_t h;
    if (e->type != OBS_BITMAP || !gn.open) {
        return;
    }
    h = e->u.bmp.hbmp;
    if (e->u.bmp.op == OBS_BMP_CREATE) {
        gn.made[h >> 3] = (uint8_t)(gn.made[h >> 3] | (1u << (h & 7u)));
    } else if (e->u.bmp.op == OBS_BMP_DELETE) {
        gn.made[h >> 3] = (uint8_t)(gn.made[h >> 3] & ~(1u << (h & 7u)));
    }
}

/* OPT-GFX-PC98-06: root 1000:06A6(out, BEF6), its start (the DAC's entries 0..15) */
static void conq98_fade(PdosMach *m, int out, const uint8_t pal[16][3])
{
    memcpy(gn.f98_pal, pal, sizeof gn.f98_pal);
    pdos_p98_fade_begin(gn.f98_cur, gn.f98_err, gn.f98_pal, out);
    pdos_p98_dac_rgb4(&m->dac, gn.f98_cur);
    gn.f98_out = (uint8_t)out;
    gn.f98_pass = 0u;
}

/* one pass and its frame (a pass a frame, as the Birth's: port choice), a tail; 0 when the passes are done */
static int conq98_pass(PdosTl *tl)
{
    if (gn.f98_pass >= PDOS_P98_FADE_PASSES) {
        return 0;
    }
    pdos_p98_fade_pass(gn.f98_cur, gn.f98_err, gn.f98_pal, gn.f98_out);
    pdos_p98_dac_rgb4(&tl->m->dac, gn.f98_cur);
    gn.f98_pass++;
    pdos_tl_wait_frames(tl, 1, gn.f98_out ? "OVL11 1198" : "OVL11 11FF");
    pdos_tl_tail(tl);
    return 1;
}

/* ---- the conquered leader's routine, O9:0F79 or (OPT-GFX-PC98-06, on the PC-98 driver's machine) OVL11 1000:1160 ----
 * It runs from one wait to the next.  Its hooks turn its loads, sprites, copies and texts into pdos_scn_end.h's parts:
 * each at the last call of the part, which then does the part's calls before it too. */
#define CONQ_DS 0x5000u                     /* its data segment and stack, and the segment its far words point at */
#define CONQ_ES 0x6000u
#define CONQ_NAME (-0x10)                   /* frame: the KING file's name, SLAM2's, the portrait, the trophy's place, */
#define CONQ_NAME2 (-0x24)                  /* the mouths' place */
#define CONQ_PORTRAIT (-0x32)
#define CONQ_PLACE (-0x26)
#define CONQ_HX (-0x28)
#define CONQ_HY (-0x2C)

static int16_t conq_local(const DosCpu *c, int off)
{
    return (int16_t)dosc_r16(c, c->ss, (uint16_t)((int)c->bp + off));
}

static uint32_t conq_slots(void)
{
    return pdos_mn()->p98 ? 0x5C24u : 0x37C4u;
}

static uint16_t conq_count(void)
{
    return pdos_mn()->p98 ? 0x9CF4u : 0xB1D4u;
}

/* the trophy is placed: the places and their count out of the machine */
static void conq_placed(PdosTl *tl, const DosCpu *c)
{
    unsigned i;
    for (i = 0u; i < (unsigned)PDOS_CONQ_SLOTS; i++) {
        gn.cq.slot[i] = (int8_t)dosc_r8(c, CONQ_ES, (uint16_t)(conq_slots() + i));
    }
    gn.cq.count = (int8_t)*own_ds(c, conq_count());
    if (!tl->m->p98) {
        (void)pdos_conq_rebuild(tl->m, &gn.pics, &gn.cq);
    }
    g_d.conq_trophies++;
    pdos_tl_step(tl, "conq_trophy", "O9:1299", conq_local(c, CONQ_PLACE));
}

static void conq_texted(PdosTl *tl)
{
    pdos_compose_note_n_drawn();
    g_d.conq_texts++;
    pdos_tl_step(tl, "conq_text", "O9:13F3", 0);
}

static void conq_shown(PdosTl *tl)
{
    pdos_compose_note_n_drawn();
    pdos_tl_step(tl, "conq_shown", "O9:1538", 0);
}

static int conq_hook(DosCpu *c, int kind, uint32_t v)
{
    PdosTl *tl = (PdosTl *)c->ctx;                   /* NULL: only the pictures' names are wanted */
    PdosMach *m;
    PdosDac target;
    uint16_t ip = c->ip;
    int wait = 0;
    int n;
    if (kind == DOSC_PROBE) {
        if (tl == NULL) {
            return DOSC_WAIT;
        }
        if (v == dosc_at(OWN_OVL, 0x0FD2u) || tl->m->vga) {
            return 0;
        }
        pdos_tl_wait_frames(tl, 0, (uint16_t)v == 0x1069u ? "O9:1069" : "O9:11F1");   /* OPT-GFX-EGA-06: no fade on EGA */
        pdos_tl_tail(tl);
        return DOSC_WAIT;
    }
    if (tl == NULL) {
        if (v == 0x1FA101A2u) {
            return DOSC_WAIT;
        }
        dosc_ret(c, kind, 0u);
        return 0;
    }
    m = tl->m;
    switch (v) {
    case 0x1FA10254u:                                /* (page, name) */
        if (ip == 0x1066u) {                         /* SLAM1 into page 1; the KING picture before it is in the cuts */
            pdos_conq_slam1(m, &gn.pics);
            pdos_tl_step(tl, "conq_leader", "O9:0F79", gn.portrait);
        } else if (ip == 0x12B0u) {
            conq_placed(tl, c);
        }
        break;
    case 0x000004D4u:                                /* (steps, red, green, blue) */
        pdos_dac_fill(&target, (uint8_t)own_arg(c, 1u), (uint8_t)own_arg(c, 2u), (uint8_t)own_arg(c, 3u));
        pdos_tl_fade(tl, &target, own_arg(c, 0u), "O9:1079");
        pdos_tl_tail(tl);
        wait = 1;
        break;
    case 0x0000084Du:                                /* the head, the upper mouth; the lower one on the strip */
        if (ip == 0x11B8u) {
            n = pdos_conq_show(m, &gn.pics, &gn.cq, conq_local(c, CONQ_HX), conq_local(c, CONQ_HY));
            pdos_compose_note_n_drawn();
            pdos_tl_step(tl, "conq_head", "O9:11B3", n);
        } else if (ip == 0x14CBu) {
            pdos_conq_strip(m, &gn.pics, conq_local(c, CONQ_HX), conq_local(c, CONQ_HY));
            conq_texted(tl);
        }
        break;
    case 0x000004AAu:                                /* (steps, palette) */
        memset(&target, 0, sizeof target);
        pdos_conq_palette(&target, &gn.pics);
        pdos_tl_fade(tl, &target, own_arg(c, 0u), "O9:124C");
        pdos_tl_tail(tl);
        wait = 1;
        break;
    case 0x0000033Au:                                /* the frames since the trophy: here the core's caption */
        c->ax = 0x7FFFu;
        gn.wait = CW_TEXT;
        wait = 1;
        break;
    case 0x018200B3u:                                /* the two lines, each with its shadow: the core's words */
        if (ip == 0x13F8u) {
            pdos_conq_lines(m, gn.line1, gn.line2);
        }
        break;
    case 0x01820134u:                                /* wait(frames): here the core's whole background */
        gn.wait = CW_WHOLE;
        wait = 1;
        break;
    case 0x000007B5u:                                /* G#10 (page, c) */
        g_d.conq_dissolves++;
        pdos_tl_step(tl, "conq_dissolve", "O9:1518", own_arg(c, 1u));
        pdos_tl_dissolve(tl, own_arg(c, 0u), (uint16_t)own_arg(c, 1u), "O9:1518");
        pdos_tl_tail(tl);
        wait = 1;
        break;
    case 0x000007FBu:
        if (ip == 0x153Du) {
            pdos_conq_page1_shown(m);
            conq_shown(tl);
        }
        break;
    default:                                         /* the library's strings, the tunes, the handles, the palettes */
        break;
    }
    dosc_ret(c, kind, 0u);
    return wait ? DOSC_WAIT : 0;
}

static int conq98_hook(DosCpu *c, int kind, uint32_t v)
{
    PdosTl *tl = (PdosTl *)c->ctx;
    PdosMach *m;
    uint16_t ip = c->ip;
    int wait = 0;
    if (kind == DOSC_PROBE) {                        /* 1190: the portrait is known */
        return tl == NULL ? DOSC_WAIT : 0;
    }
    if (v == 0x1AC301A0u) {                          /* the room for the locals */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    }
    if (tl == NULL) {
        dosc_ret(c, kind, 0u);
        return 0;
    }
    m = tl->m;
    switch (v) {
    case 0x000006A6u:                                /* (out, palette) */
        if (own_arg(c, 0u) != 0) {
            uint8_t now[16][3];
            pdos_tl_step(tl, "conq_leader", "OVL11 1160", gn.portrait);
            pdos_p98_rgb4_of_dac(&m->dac, now);      /* from the colours now */
            conq98_fade(m, 1, (const uint8_t(*)[3])now);
        } else {
            conq98_fade(m, 0, (const uint8_t(*)[3])gn.pal98);
        }
        gn.wait = CW_FADE98;
        wait = 1;
        break;
    case 0x1A1B0302u:                                /* SLAM1 into page 2, once ([40C6]) */
        gn.slam98 = 1u;
        if (!pdos_conq98_slam1(m, pdos_p98_pic("SLAM1.PIC"), gn.pal98)) {
            memcpy(gn.pal98, gn.f98_pal, sizeof gn.pal98);   /* none: the colours before the fade */
            g_d.conq_pic_missing++;
        }
        break;
    case 0x1A1B0392u:                                /* sprite n of SLAM2: a handle of ours */
        c->ax = (uint16_t)(own_arg(c, 0u) + 1);
        break;
    case 0x00DC0255u:
        if (ip == 0x11F5u) {                         /* page 2 to the screen */
            pdos_conq98_bg(m);
            pdos_compose_note_n_drawn();
            pdos_tl_step(tl, "conq_head", "OVL11 11F0", 0);
        } else if (ip == 0x153Cu) {
            pdos_conq98_bg(m);
            conq_shown(tl);
        }
        break;
    case 0x00DC0012u:                                /* the frame counter's restart */
        conq_placed(tl, c);
        break;
    case 0x00DC000Eu:
        c->ax = 0x7FFFu;
        gn.wait = CW_TEXT;
        wait = 1;
        break;
    case 0x032100E0u:
        if (ip == 0x140Fu) {
            pdos_conq98_lines(m, gn.line1, gn.line2, 0);
        }
        break;
    case 0x00DC02B0u:                                /* the trophy on the strip */
        (void)pdos_conq98_strip(m, gn.slam2_ok ? &gn.slam2_98 : NULL, gn.portrait, gn.victim);
        conq_texted(tl);
        break;
    case 0x00920004u:
        gn.wait = CW_WHOLE;
        wait = 1;
        break;
    default:
        break;
    }
    dosc_ret(c, kind, 0u);
    return wait ? DOSC_WAIT : 0;
}

/* the routine from its beginning up to where the portrait is known; 0 without the edition */
static int conq_enter(int16_t victim, int16_t tribe)
{
    DosCpu *c = &gn.vm86;
    int is98 = pdos_mn()->p98 != 0u;
    uint32_t w;
    unsigned i;
    own_cpu(c, &g_mem, (uint16_t)CONQ_DS, 1, is98 ? conq98_hook : conq_hook, NULL);
    c->ss = c->ds;                                   /* as in the programs */
    c->sp = OWN_BP;
    gn.wait = CW_NONE;
    w = (uint32_t)(uint16_t)tribe;
    for (i = 0u; i < (unsigned)PDOS_CONQ_SLOTS; i++) {
        dosc_w8(c, CONQ_ES, (uint16_t)(conq_slots() + i), (uint8_t)gn.cq.slot[i]);
    }
    *own_ds(c, conq_count()) = (uint8_t)gn.cq.count;
    if (is98) {
        own_w(c, 0x7502u, (int)CONQ_ES);
        own_w(c, 0x40C6u, gn.slam98);
        own_w(c, 0xBFBAu + 2u * (unsigned)victim, tribe);
        *own_ds(c, 0x38FAu + w) = g_u8(PDOS_T_LEADER_PORTRAIT, w);
    } else {
        own_w(c, 0x642Cu, (int)CONQ_ES);
        own_w(c, 0x642Eu, (int)CONQ_ES);
        own_w(c, 0x6430u, (int)CONQ_ES);
        own_w(c, 0xD762u, pdos_mn()->vga != 0u);
        own_w(c, 0xD7F4u + 2u * (unsigned)victim, tribe);
        *own_ds(c, 0x3938u + w) = g_u8(PDOS_T_LEADER_PORTRAIT, w);
    }
    dosc_push(c, 0u);                                /* the year: the core's words are drawn */
    dosc_push(c, (uint16_t)victim);
    dosc_enter(c, is98 ? OWN_OVL98 : OWN_OVL, is98 ? 0x1160u : 0x0F79u, 1);
    return (is98 ? rc_leader98(c) : rc_leader(c)) == DOSC_WAIT;
}

/* 1 when the program takes the EGA's SLAM2 (O9:10A1..10CE: its name's fourth letter) */
static int conq_slag2(void)
{
    DosCpu c;
    own_cpu(&c, &g_mem, (uint16_t)CONQ_DS, 1, conq_hook, NULL);
    c.ss = c.ds;
    own_w(&c, 0xD762u, pdos_mn()->vga != 0u);
    (void)own_at(&c, rc_leader, OWN_OVL, 0x10A1u);
    return dosc_r8(&c, c.ss, (uint16_t)((int)OWN_BP + CONQ_NAME2 + 3)) != 0u;
}

/* the timeline's program: the routine from wait to wait */
static int conq_prog(PdosTl *tl)
{
    for (;;) {
        if (gn.wait == CW_FADE98 && conq98_pass(tl)) {
            return 1;
        }
        if (gn.wait == CW_TEXT && !gn.text) {        /* O9:135A..1367: 240 frames; here until the core's caption */
            pdos_tl_hold(tl, "O9:1367");
            return 1;
        }
        if (gn.wait == CW_WHOLE && !gn.whole) {
            pdos_tl_hold(tl, "O9:14E9");
            return 1;
        }
        gn.wait = CW_NONE;
        gn.vm86.ctx = tl;
        if ((tl->m->p98 ? rc_leader98(&gn.vm86) : rc_leader(&gn.vm86)) != DOSC_WAIT) {
            return 0;                                /* O9:1540: page 1 is shown */
        }
        if (gn.wait == CW_NONE) {                    /* a wait of the timeline's */
            return 1;
        }
    }
}

/* the core's ShowConqueredCivLeader(victim, year) entry: the leader's pictures and place, O9:0F79 started */
static void conq_leader(const ObsProbe *p)
{
    int ok = 1;
    int16_t victim = arg16(p, 0u);
    int16_t tribe;
    int kp = -1, kl = -1;
    uint8_t core_p = 0u;
    uint32_t w;
    unsigned i;
    int slag;
    if (pdos_tl_running(&g_tc)) {
        pdos_tl_finish(&g_tc, p->t_us);             /* the last leader's tail at once */
    }
    gn.text = 0u;
    gn.whole = 0u;
    gn.line1[0] = '\0';
    gn.line2[0] = '\0';
    gn.portrait = -1;
    tribe = victim >= 0 && victim <= 7 ? (int16_t)rd16(VA_PLAYER_CIV_ID + 2u * (uint32_t)victim, &ok) : -1;
    if (!ok || tribe < 0 || tribe >= PDOS_LEADER_TRIBES) {
        g_d.conq_unread++;
        return;
    }
    gn.victim = victim;
    slag = !pdos_mn()->p98 && conq_slag2();
    if (!conq_enter(victim, tribe)) {
        g_d.conq_unread++;
        return;
    }
    gn.portrait = conq_local(&gn.vm86, CONQ_PORTRAIT);
    if (g_q.read(VA_TRIBE_PORTRAIT + (uint32_t)tribe, &core_p, 1u) != 1u || (int8_t)core_p != gn.portrait) {
        g_d.conq_portrait_differs++;                 /* the core's g_tribePortraitIndices (1180:180D) */
    }
    if (pdos_mn()->p98) {
        /* OPT-GFX-PC98-06, OVL11 1000:1160: SLAM2.SPC (SLAM1.PIC at the first fade's end), no KING picture and no
           face; a missing file is counted and the leader shown without it */
        uint32_t len = 0u;
        const uint8_t *b = pdos_p98_file("SLAM2.SPC", &len);
        gn.slam2_ok = (uint8_t)(b != NULL && pdos_p98_spc_open(b, len, &gn.slam2_98) == PDOS_D_OK);
        if (!gn.slam2_ok) {
            g_d.conq_pic_missing++;
        }
        g_d.conq_leaders++;
        pdos_tl_start(&g_tc, PDOS_SEQ_FX_FADE, p->t_us);
        return;
    }
    if (!pdos_leader_king_files(gn.portrait, &kp, &kl)) {
        g_d.conq_unread++;
        gn.portrait = -1;
        return;
    }
    if (dosc_r8(&gn.vm86, gn.vm86.ss, (uint16_t)((int)gn.vm86.bp + CONQ_NAME + 3)) != 0u) {
        kp = gn.portrait == 0 ? PDOS_F_KINK00_PIC : PDOS_F_KINK03_PIC;   /* OPT-GFX-EGA-06, O9:0FBB..0FCE: 'k' */
    }
    gn.pics.king = g_q.pic(kp);
    gn.pics.king_pal = g_q.pic(kl);
    gn.pics.slam1 = g_q.pic(PDOS_F_SLAM1_PIC);
    gn.pics.slam2 = g_q.pic(!slag ? PDOS_F_SLAM2_PIC : PDOS_F_SLAG2_PIC);   /* O9:10B1..10B8: 'g' on EGA */
    gn.pics.slam1_pal = g_q.pic(PDOS_F_SLAM1_PAL);
    if (!pdos_conq_pics_ok(&gn.pics)) {
        g_d.conq_pic_missing++;
        gn.portrait = -1;
        return;
    }
    w = 2u * (uint32_t)gn.portrait;                  /* the faces' places, which O9:1161..11A2 turn into the mouths' */
    for (i = 0u; i < 2u; i++) {
        dosc_w16(&gn.vm86, CONQ_ES, (uint16_t)(0x10u + 2u * (w + i)), g_q.u16(PDOS_T_LEADER_FACE_X, w + i));
        dosc_w16(&gn.vm86, CONQ_ES, (uint16_t)(0x48u + 2u * (w + i)), g_q.u16(PDOS_T_LEADER_FACE_Y, w + i));
    }
    g_d.conq_leaders++;
    pdos_tl_start(&g_tc, PDOS_SEQ_FX_FADE, p->t_us);
}

/* the core's final caption strip: O9:0E5B..0F32 (the panel and the two lines); the trophies compared */
static void conq_final(uint64_t t_us)
{
    uint8_t core[1 + PDOS_CONQ_SLOTS];
    int i, same = 1;
    if (pdos_tl_running(&g_tc)) {
        pdos_tl_finish(&g_tc, t_us);
    }
    if (pdos_mn()->p98) {
        pdos_conq98_lines(pdos_mn(), gn.hails, gn.name, 1);   /* OPT-GFX-PC98-06: OVL11 1000:102A..10F8 */
    } else {
        pdos_conq_final(pdos_mn(), gn.hails, gn.name);
    }
    pdos_compose_note_n_drawn();
    g_d.conq_finals++;
    if (g_q.read(VA_TROPHY_COUNT, core, sizeof core) != sizeof core || (int8_t)core[0] != gn.cq.count) {
        same = 0;
    }
    for (i = 0; same && i < PDOS_CONQ_SLOTS; i++) {
        same = (core[1 + i] == 0xFFu) == (gn.cq.slot[i] == -1);   /* the places taken (the core's cells differ) */
    }
    if (!same) {
        g_d.conq_trophy_differs++;
    }
    log_step("conq_final", "O9:0E5B", gn.cq.count, t_us);
}

static void d7n_begin(const ObsProbe *p)
{
    if (pdos_tl_running(&g_tc)) {
        pdos_tl_abandon(&g_tc, p->t_us);
    }
    d7m_begin(p);                                    /* the play palette, page 0 filled 0, the rows ready */
    memset(&gn, 0, sizeof gn);
    if (!g.shown) {
        return;
    }
    gn.open = 1u;
    gn.portrait = -1;
    if (p98()) {
        g.exit_kind = (uint8_t)PDOS_EXIT_NONE;       /* OPT-GFX-PC98-06: OVL11 1000:110A..1150, black and 533C's play
                                                        palette at once (no fade) */
    }
    pdos_conq_reset(&gn.cq);                        /* O9:0DF4..0E12 */
    g_d.conquests++;
}

static void d7n_enter(const ObsProbe *p)
{
    if (g.def == NULL || g.def->row != ROW_CONQ) {
        return;
    }
    if (p->id == OBS_P_GR_DialogOpen && p->ra == RA_CONQ_DLG) {
        d7n_begin(p);
        return;
    }
    if (!gn.open) {
        return;
    }
    switch (p->id) {
    case OBS_P_ShowConqueredCivLeader:
        conq_leader(p);
        break;
    case OBS_P_DrawCenteredShadowedScreenText:      /* (text far, x, y, colour) */
        if (p->ra == RA_CL_LINE1) {
            rd_text(arg32(p, 0u), gn.line1, sizeof gn.line1);
        } else if (p->ra == RA_CL_LINE2) {
            rd_text(arg32(p, 0u), gn.line2, sizeof gn.line2);
        } else if (p->ra == RA_CONQ_HAILS) {
            rd_text(arg32(p, 0u), gn.hails, sizeof gn.hails);
        } else if (p->ra == RA_CONQ_NAME) {
            rd_text(arg32(p, 0u), gn.name, sizeof gn.name);
        }
        break;
    case OBS_P_CopyPortToWindow:
        if (p->ra == RA_CL_TEXT) {
            gn.text = 1u;
            pdos_tl_wake(&g_tc, p->t_us);
        } else if (p->ra == RA_CL_WHOLE) {
            gn.whole = 1u;
            pdos_tl_wake(&g_tc, p->t_us);
        } else if (p->ra == RA_CONQ_STRIP) {
            conq_final(p->t_us);
        }
        break;
    default:
        break;
    }
}

static void d7n_run(uint64_t t_us)
{
    if (pdos_tl_running(&g_tc)) {
        pdos_tl_run(&g_tc, t_us);
    }
}

static void d7n_end(uint64_t t_us)
{
    if (pdos_tl_running(&g_tc)) {
        pdos_tl_abandon(&g_tc, t_us);
    }
    memset(&gn, 0, sizeof gn);
}

static void d7n_set_log(void)
{
    pdos_tl_set_log(&g_tc, g_log, g_log_ctx);
}

static void d7n_reset(void)
{
    memset(&gn, 0, sizeof gn);
    if (g_u8 == NULL) {
        g_u8 = def_u8;
    }
    pdos_tl_session_init(&g_tcs);
    g_tcs.fade_measured = 1u;                        /* M4: in play the session's first fade is long past */
    pdos_tl_bind(&g_tc, conq_prog, pdos_mn(), &g_tcs, NULL);
    pdos_tl_set_log(&g_tc, g_log, g_log_ctx);
}

void pdos_report_advance(uint64_t now_us)
{
    d7n_run(now_us);
}
/* ---- end of extension D7n ---- */

/* ---- the advisor portraits ------------------------------------------------------------------------------------- */
/* GetCourtStyle 1160:3487 of civ.exe for player 0 */
static int style_hook(DosCpu *c, int kind, uint32_t v)
{
    int *modern = (int *)c->ctx;                     /* in: the advance known; out: and asked for */
    (void)v;                                         /* PlayerKnowsAdvance 1170:3181 */
    c->ax = (uint16_t)(modern[0] != 0);
    modern[1] = modern[0] != 0;
    dosc_ret(c, kind, 0u);
    return 0;
}

int pdos_report_govt_file(int government, int modern)
{
    static const int files[2][4] = {
        {PDOS_F_GOVT0A_PIC, PDOS_F_GOVT1A_PIC, PDOS_F_GOVT2A_PIC, PDOS_F_GOVT3A_PIC},
        {PDOS_F_GOVT0M_PIC, PDOS_F_GOVT1M_PIC, PDOS_F_GOVT2M_PIC, -1}};    /* govt3m: no DOS file */
    DosCpu c;
    int m[2];
    int d;
    m[0] = modern;
    m[1] = 0;
    own_cpu(&c, &g_mem, 0x1420u, 0, style_hook, m);
    dosc_w16(&c, 0x12D8u, 0x3B8Au, (uint16_t)government);      /* g_government[0] */
    dosc_push(&c, 0u);
    dosc_enter(&c, 0x1160u, 0x3487u, 1);
    if (rc_style(&c) != DOSC_DONE) {
        return -1;
    }
    d = (int16_t)c.ax - (m[1] ? IM_STYLE_MODERN : 0);
    return d >= 0 && d < 4 ? files[m[1]][d] : -1;
}

int pdos_report_portraits_load(PdosMach *m, const PdosPic *govt)
{
    PdosSurf *p2;
    int y;
    if (m == NULL || govt == NULL || govt->px == NULL || govt->w < (unsigned)IM_PP_W || govt->h < (unsigned)IM_PP_H) {
        return 0;
    }
    p2 = &m->page[2];
    for (y = 0; y < IM_PP_H; y++) {                  /* O5:1B68..1B84: G#20 page 1 to page 2 */
        uint8_t *row = p2->px + (size_t)(IM_PP_Y + y) * (size_t)p2->stride + (size_t)IM_PP_X;
        memcpy(row, govt->px + (size_t)y * govt->w, (size_t)IM_PP_W);
        if (pdos_surf_ega(p2) != NULL) {             /* OPT-GFX-EGA-05: page 1 holds it through its E0 table */
            int x;
            for (x = 0; x < IM_PP_W; x++) {
                row[x] = pdos_ega_pic_px(govt, row[x], x, y);
            }
        }
    }
    pdos_surf_dirty(p2, IM_PP_X, IM_PP_Y, IM_PP_X + IM_PP_W, IM_PP_Y + IM_PP_H);
    return 1;
}

int pdos_report_portraits(void)
{
    int ok = 1;
    int16_t human = (int16_t)rd16(VA_HUMAN, &ok);
    int16_t gov;
    int modern = 0;
    int file;
    if (!ok || human < 0 || human > 7) {
        g_d.portrait_none++;
        return 0;
    }
    gov = (int16_t)rd16(VA_GOVERNMENT + 2u * (uint32_t)human, &ok);
    if (human != 0) {                                /* PlayerKnowsAdvance 1170:3196: never for player 0 */
        uint16_t w = rd16(VA_KNOWN_ADV + 10u * (uint32_t)human + 2u * (ADVANCE_MODERN / 16), &ok);
        modern = (w >> (ADVANCE_MODERN % 16)) & 1;
    }
    file = ok ? pdos_report_govt_file(gov, modern) : -1;
    /* loaded at each use (a small picture): page 2's art is loaded again by the profile's reset (pdos_page2_from_store,
       whose rows 140..199 these overwrite as O5:1AF6 does after O5:1484) */
    if (file < 0 || !pdos_report_portraits_load(pdos_ma(), g_q.pic(file))) {
        g_d.portrait_none++;
        return 0;
    }
    g_d.portraits++;
    return 1;
}

int pdos_report_modern(void)
{
    int ok = 1;
    int16_t human = (int16_t)rd16(VA_HUMAN, &ok);
    uint16_t w;
    if (!ok || human <= 0 || human > 7) {
        return 0;
    }
    w = rd16(VA_KNOWN_ADV + 10u * (uint32_t)human + 2u * (ADVANCE_MODERN / 16), &ok);
    return ok && ((w >> (ADVANCE_MODERN % 16)) & 1u) != 0u;
}

void pdos_report_portrait(PdosMach *m, int n, PdosPort *dst, int16_t x, int16_t y)
{
    const PdosPort *src;
    if (m == NULL || dst == NULL || n < 0 || n > 3) {
        return;
    }
    src = pdos_mach_port(m, 2);
    if (src == NULL) {
        return;
    }
    pdos_copy_rect(src, (int16_t)(IM_PP_X + IM_PO_W * n), IM_PP_Y, (uint16_t)IM_PO_W, (uint16_t)IM_PP_H, dst, x, y);   /* O14:0206..0226: G#20 */
}
