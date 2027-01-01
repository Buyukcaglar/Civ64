/*
 * pdos_scn_init.h - the DOS introduction text after the setup (extension D5d; SCENES 9.6; DOS-PROFILE row 27; draft B
 * 9.3, Choice B11, RV2-18; draft C C.9, C.12.7 I-wait).  The core's dialog 151 (RunNewGameSetup's GR_DialogOpen
 * exit ra 10E8:10BE, PdosCore.dlg_intro_text) is shown as the DOS program's O5:0657..07BD, drawn on page 0 of the
 * N machine pdos_mn() from DOS static content and the core's state:
 *
 *   - font 1 (O5:065B); the tokens (R:1F4D:0471, pdos_tokens) "$RPLC1" = the core's leader name (O5:0660..066E:
 *     strcpy([30BE], [19A2 + 2 human])) and "$US" = the core's tribe plural (O5:0676..0684: [30B8], [1992 + ...]),
 *     both folded (B 10.4); the other three tokens empty (what DOS last stored there is not modelled);
 *   - the text: KING.TXT's section INIT_SECTION through E's section reader (R:1F4D:044F: R:1F4D:01AD into
 *     DGROUP:BA06, the tokens, R:1F4D:0000(80) = pdos_wrap_prepare), then for each advance i < 72 the core's human
 *     knows (O5:06B6..070F; the core's own test PlayerKnowsAdvance 1170:3190, g_civKnownAdvances) the DOS name of
 *     ADVANCE_NAMES record i (22 bytes, O5:06C9..06D7) and INIT_SEP, and INIT_BREAK after the second one
 *     (O5:06EF..0705), then INIT_ROADS (O5:0711); the tribe's tune (R:01A8:046C, O5:0721..0738) is sound, not
 *     modelled;
 *   - the screen: R:0000:0BFA(0, 0, 320, 200, 15) (O5:0745..0759), the ornamental border R:0866:260E (pdos_border,
 *     its tile set from the presentation-local generator of effect "border", B 9.3, Choice B11), the core
 *     difficulty's portrait from page 1 (DIFFS.PIC; x 80 for an odd level, else 21; y 35 d + 6; 53 x 47) copied to
 *     (134, 20) (O5:0766..0799, G#20), and the text through R:1F4D:0088(99, 88, 81, 0) = pdos_wrap_draw in colour 0
 *     (O5:07A1..07B0);
 *   - the view is shown from the dialog's open (a probe step) until its window is destroyed or the core leaves its
 *     setup; R:1459:0918's wait is the core's (I-wait, pdos_adapt.c).
 *
 * RV2-18: the instance starts (pdos_fx_start, its ordinal; the generator seeded from it) only in pdos_init_sync at a
 * sequencer step (on_event, on_probe, advance), whether the profile is shown or not; frame(), peek() and a profile
 * switch draw nothing and draw no number.  The core's names, difficulty and advances are read with w16q_* (under
 * CIV_OBSERVER, at the probe and event steps only) or through the test query.  No emulation writes, no clock, never
 * g_randSeed (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_INIT_H
#define PDOS_SCN_INIT_H

#include <stdint.h>

struct PdosCore;

/* ---- code immediates (C.5.5), each with its listing address ------------------------------------------------- */
#define PDOS_INIT_FONT 1             /* O5:065B: mov word ptr [bx+10h], 1 */
#define PDOS_INIT_SCREEN 15          /* O5:0745: R:0000:0BFA(0, 0, 320, 200, 0Fh) */
#define PDOS_INIT_PORTRAIT_X 0x86    /* O5:076A: the portrait's x 134 */
#define PDOS_INIT_PORTRAIT_Y 0x14    /* O5:0766: its y 20 */
#define PDOS_INIT_COLUMNS 0x63       /* O5:07AC: R:1F4D:0088's 99 columns */
#define PDOS_INIT_TEXT_X 0x58        /* O5:07A8: x 88 */
#define PDOS_INIT_TEXT_Y 0x51        /* O5:07A4: y 81 */
#define PDOS_INIT_PREPARE 0x50       /* R:1F4D:0464: R:1F4D:0000(80) inside R:1F4D:044F */
#define PDOS_INIT_ADVANCES 0x48      /* O5:070B: cmp [bp-0Ah], 48h */
#define PDOS_INIT_ADV_RECORD 0x16    /* O5:06C9: 22 bytes an advance record (its name first) */
#define PDOS_INIT_BREAK_AT 2         /* O5:06F2: cmp [bp-2], 2 */
#define PDOS_INIT_BUF 2048           /* the text's buffer (DGROUP:BA06's size is not modelled; every text fits) */
#define PDOS_INIT_NAME 32            /* the core's name fields (g_leaderNames, g_civPluralNames: 32 bytes) */
/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 4.3): the PC-98's screen OVL07 0837..08A0 on the PC-98 driver: the
 * fill in colour 14, no tile border but three rectangles (root 154C:2D4A: DrawRect 2243:09B8 at PC-98 (6, 6, 628,
 * 388), (4, 4, 632, 392), (3, 3, 634, 394) in colour 15, pdos_p98_frame), DOS's portrait and text places, the text
 * in colour 15.  In the PC-98's DIFFS.PIC palette 14 is black and 15 white. */
#define PDOS_INIT_SCREEN_P98 14      /* OVL07 0837..0847: FillRect(0, 0, 640, 400, 0Eh) */
#define PDOS_INIT_FRAME_P98 15       /* root 154C:2D4A's colour 0Fh (OVL07 084F) */
#define PDOS_INIT_TEXT_P98 15        /* OVL07 0890: 490E(C6h, B0h, A2h, 0Fh): DOS's (99, 88, 81) at 2x, colour 0Fh */

/* what the view reads of the core (civ_layout.h) */
typedef struct PdosInitCore {
    int16_t human;                   /* g_humanPlayer */
    int16_t difficulty;              /* g_difficultyLevel */
    char leader[PDOS_INIT_NAME];     /* g_leaderNames[human], NUL-terminated */
    char plural[PDOS_INIT_NAME];     /* g_civPluralNames[human] */
    uint16_t adv[5];                 /* g_civKnownAdvances[human][0..4] */
} PdosInitCore;
typedef int (*PdosInitQ)(PdosInitCore *out);
void pdos_init_set_query(PdosInitQ q);   /* NULL: the default (w16q_rd16 / w16q_read) */

/* the step line for the timeline log: op "init_text", the DOS address, the border instance's ordinal, t_us */
typedef void (*PdosInitLogFn)(const char *op, const char *dos, int32_t arg, uint64_t t_us);
void pdos_init_set_log(PdosInitLogFn fn);

/* the profile's reset (from pdos_setup_reset): nothing shown */
void pdos_init_reset(void);
/* every sequencer step: the core's dialog 151 open starts and draws the view (only at a core point: a probe or event
 * step), its window's destruction or the core's leaving its setup ends it; 1 while the view is shown */
int pdos_init_sync(const struct PdosCore *c, uint64_t t_us, int core_point);
/* the view ends (C.11.6, a new Birth, the sequencer's reset): nothing is drawn */
void pdos_init_abandon(void);
/* 1 while the view is shown (scene row 27 ready) */
int pdos_init_shown(void);
/* the core's dialog-151 window while the view is shown, else 0 (I-wait's class X window) */
uint16_t pdos_init_wnd(void);

/* ---- tests ------------------------------------------------------------------------------------------------------ */
uint32_t pdos_init_ordinal(void);        /* the shown (or last) instance's ordinal of effect "border" */
const uint8_t *pdos_init_text(void);     /* the last text drawn (NUL-terminated), "" none */

#endif /* PDOS_SCN_INIT_H */
