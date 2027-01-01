/*
 * pdos_scn_custom.h - the DOS Customize World screens (extension D5e; SCENES 7.4, 10.3; DOS-PROFILE rows 6, 20, 116;
 * draft C C.7.4, C.9, C.12.7 I-custom; orchestrator ruling 9; ruling 5 reversed by the user, D5eR).  The core's
 * dialog 143 (CustomizeWorldDialog's
 * GR_DialogOpen exit ra 1108:0290, PdosCore.dlg_custom) is shown as the DOS program's R:01A8:0591..0792, drawn on
 * page 0 of the N machine pdos_mn() from DOS static content and the core's state:
 *
 *   - the transition (a TX effect, C.9): from the dialog's open, a timeline of sequence PDOS_SEQ_FX_FADE runs the
 *     listing: the pointer hidden (R:01A8:0591: R:01A8:0268), the disk check R:01A8:02A4(7, 1L) (no output on a
 *     hard disk), the fade to black of 5 steps (R:01A8:05B6: R:0000:04D4(5, 0, 0, 0); 30 frames, one more for the
 *     session's first fade, M4), then the screen filled black (R:01A8:05D1), CUSTOM.PIC with its palette into page
 *     1 (R:01A8:05E1: R:1FA1:0220(1, "custom.pic")), page 1 copied to the screen (R:01A8:0611, G#20) and the
 *     pointer shown (R:01A8:0619: R:01A8:0250).  The fade's wait is a tail: when the core's dialog ends during the
 *     fade, the rest completes at once (pdos_tl_finish);
 *   - the questions: question q (0..3) is the frameless menu box R:0238:0008(text, 200, y) with the texts
 *     CUSTOM_LAND, CUSTOM_TEMP, CUSTOM_CLIMATE, CUSTOM_AGE (DGROUP:1B48, 1B6F, 1BA0, 1BC5) at y 1, 51, 101, 151
 *     (R:01A8:0643, 06A0, 06FD, 075A) in the port's current font, DOS's three items only (D5eR, the user's
 *     direction of 2026-10-16: no Cancel row, reversing ruling 5; the core's Cancel button 0x66 is Windows-only:
 *     Escape is DOS's -1, the question asked again); a question left stays as drawn (DOS draws nothing over it);
 *   - the highlight of each box drawn is the core's current selection in its group (g_worldParams[q], the radio
 *     index 0..2 CustomizeWorldDialog keeps; C.12.7: the core's decision), read at the probe and event steps, so a
 *     Windows radio click is shown in every drawn box at the core point that follows it (D5eR item 2: a Windows
 *     radio click selects, as DOS Up and Down do; it does not answer the DOS question, whose order stays DOS's);
 *   - the view's question q starts at 0 and moves on with each DOS choice the adapter makes (pdos_custom_next,
 *     C.12.7); after the fourth the four boxes stay until the core's next screen;
 *   - the help screen (SCENES 10.3, O4:0000; row 116, ruling 9): while the core's ShowHelpNote shows dialog 135
 *     during the questions, the screen is saved (R:0866:25B6), filled with colour 2 (O4:0065), the topic's name
 *     HELP_PREFIX + strupr(topic) (O4:0006..002B; the topics CUSTOM_HELP_LAND .. _AGE, DGROUP:1B6A, 1B94, 1BBD,
 *     1BFE, of the view's question) centred at (160, 192) in colour 0 (O4:007C) and HELP.TXT's section of that
 *     name (R:1F4D:01AD into DGROUP:BA06) through R:1F4D:0088(32, 32, 32, 15) (O4:008E); no section: no help
 *     screen (O4:0045).  At the dialog's end the screen is restored (R:0866:25D7) and the question is asked again;
 *     after the fourth question's help the listing asks the third again (R:01A8:078C jumps to 072F), and so does
 *     the view.
 *
 * The view holds rows 6 and 20 from CustomizeWorldDialog's entry in the title (the title's screen stays until the
 * transition: no A frame between), runs from the dialog's open (a probe step) until its window is destroyed, and
 * ends when the core leaves its Customize scene; frame(), peek() and a profile switch draw nothing.  The core's
 * state is read with w16q_* (under CIV_OBSERVER, at the probe and event steps only) or through the test query.  No
 * emulation writes, no clock, no generator, never g_randSeed (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_CUSTOM_H
#define PDOS_SCN_CUSTOM_H

#include <stdint.h>

#include "pdos_tl.h"

struct PdosCore;
struct PdosMenuBox;
struct ObsEvent;

/* ---- code immediates (C.5.5), each with its listing address ------------------------------------------------- */
#define PDOS_CUSTOM_QUESTIONS 4
#define PDOS_CUSTOM_ITEMS 3          /* three items a question (the core's three radios a group) */
#define PDOS_CUSTOM_X 0xC8           /* R:01A8:0647: R:0238:0008's x 200 */
#define PDOS_CUSTOM_Y0 1             /* R:01A8:0643: y 1, then 33h, 65h, 97h (R:01A8:06A0, 06FD, 075A) */
#define PDOS_CUSTOM_DY 0x32
#define PDOS_CUSTOM_FADE 5           /* R:01A8:05B2: R:0000:04D4(5, 0, 0, 0) */
#define PDOS_CUSTOM_HELP_SCREEN 2    /* O4:0051: R:0000:0BFA(0, 0, 320, 200, 2) */
#define PDOS_CUSTOM_HELP_NAME_X 0xA0 /* O4:0074: R:0182:00B3(name, 160, 192, 0) */
#define PDOS_CUSTOM_HELP_NAME_Y 0xC0
#define PDOS_CUSTOM_HELP_COLUMNS 0x20   /* O4:008B: R:1F4D:0088(32, 32, 32, 15) */
#define PDOS_CUSTOM_HELP_TEXT_X 0x20
#define PDOS_CUSTOM_HELP_TEXT_Y 0x20
#define PDOS_CUSTOM_HELP_COLOUR 15
#define PDOS_CUSTOM_BUF 2048         /* DGROUP:BA06's size is not modelled (every section fits) */
#define PDOS_CUSTOM_NAME 24          /* O4:0003: the name's buffer [bp-18h] */
/* the core's controls of dialog 143 (CustomizeWorldWndProc 1108:0705, CustomizeWorldDialog 1108:0596..05BE) */
#define PDOS_CUSTOM_REGION 0x323u    /* group q item i: 0x323 + 4q + i (i < 3); 0x326 + 4q: group q's help region */
#define PDOS_CUSTOM_OK 0x65u
#define PDOS_CUSTOM_CANCEL 0x66u     /* D5eR: Windows-only (no DOS form) */
#define PDOS_CUSTOM_ROW_CANCEL (-3)  /* D5e's added Cancel row's item; D5eR: no row maps to it */

enum {
    PDOS_CU_NONE = 0,                /* no Customize view */
    PDOS_CU_FADE,                    /* the transition (its timeline runs) */
    PDOS_CU_ASK,                     /* question q's box */
    PDOS_CU_HELP,                    /* the help screen */
    PDOS_CU_DONE,                    /* the four questions answered: the screen stays */
    PDOS_CU_WAIT                     /* CustomizeWorldDialog entered, dialog 143 not yet open: page 0 (the title's
                                        screen) stays, rows 6 and 20 ready */
};

/* the profile's reset: no view, the timeline idle (bound to pdos_mn(), `ses`, the step log) */
void pdos_custom_reset(PdosTlSession *ses);
/* the step log (the sequencer's timeline.log sink; NULL: none) */
void pdos_custom_set_log(PdosLogFn fn, void *ctx);
/* C.11.6: an unexpected order: the view ends (the timeline abandoned) */
void pdos_custom_abandon(uint64_t t_us);
/* CustomizeWorldDialog's entry in the title (R:01A8:0591 is reached): rows 6 and 20 ready, page 0 untouched */
void pdos_custom_enter(uint64_t t_us);
/* the core opened dialog 143 (its GR_DialogOpen exit, a probe step): the transition starts at t */
void pdos_custom_open(const struct PdosCore *c, uint64_t t_us);
/* the timeline to t (every sequencer step), then the first box when it has ended */
void pdos_custom_run(uint64_t t_us);
/* the windows of dialog 135 (the help) while the view runs */
void pdos_custom_on_event(const struct ObsEvent *e);
/* every sequencer step (core_point: a probe or event step, where the core's state is read) */
void pdos_custom_sync(const struct PdosCore *c, uint64_t t_us, int core_point);

int pdos_custom_phase(void);         /* PDOS_CU_* */
int pdos_custom_q(void);             /* the view's question, -1 none */
int pdos_custom_pointer_hidden(void);    /* R:01A8:0268 .. 0250 (the transition), O4:0047 .. 00A0 (the help) */
uint16_t pdos_custom_help_wnd(void);     /* the core's help dialog 135 while the view knows it open (the help screen
                                           shows, or HELP.TXT has no section for the topic), else 0 */
/* the current question's box and its row map (row -> 4q + i for item i), NULL none */
const struct PdosMenuBox *pdos_custom_box(void);
const int8_t *pdos_custom_rows(int *n);
/* the adapter's DOS choice in the current question (C.12.7): the next question; 0 when there is none */
int pdos_custom_next(uint64_t t_us);
/* dialog 143's control `id` (0 none or unread) */
uint16_t pdos_custom_ctl(uint16_t id);
const PdosTl *pdos_custom_tl(void);

/* ---- tests --------------------------------------------------------------------------------------------------- */
typedef struct PdosCustomCore {
    int16_t sel[PDOS_CUSTOM_QUESTIONS];  /* g_worldParams[0..3] */
} PdosCustomCore;
typedef int (*PdosCustomQ)(uint16_t dlg, PdosCustomCore *out);
void pdos_custom_set_query(PdosCustomQ q);  /* NULL: the default (w16q_rd16, w16q_wnd) */
int pdos_custom_drawn(int q);              /* box q is on the screen */
int pdos_custom_box_sel(int q);            /* D5eR: box q's highlighted item as drawn, -1 none or not drawn */
/* D5eR item 2, the harness's check at each presented frame (never called by the profile): the drawn boxes whose
 * highlight differs from the core's selection of their group read now (the query; under CIV_OBSERVER
 * w16q_rd16), while the questions are asked; 0 outside them or when the core cannot be read */
int pdos_custom_stale(void);
const uint8_t *pdos_custom_help_text(void);    /* DGROUP:BA06 as the help screen drew it */

#endif /* PDOS_SCN_CUSTOM_H */
