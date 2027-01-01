/*
 * psnes_quiz.h - the SNES graphics' quiz (OPT-GFX-SNES-05; docs/snes-graphics-record.md 34).
 *
 * The edition has no quiz.  While the core's AskCivilizationQuizQuestion (1178:0022, dialog 149) runs, the profile
 * shows its page in the edition's advance page layout (psnes_pedia.h, psnes_quiz_draw): the asked advance's picture
 * (GR_PicRead's 44Ch + advance at 1178:01E8) in the gold frame, the title and the pages (DrawCenteredScreenText at
 * 1178:0106, 033F) in the box beside it, the core's text (TextBoxSetup at 1178:01BB, 065A, 0731: the question red,
 * the correct answer's text blue, the wrong one's red) and the question of MenuZ (1178:05BE) in the lower box, six
 * lines at a time, then its answers, each with the two advances the core named for it (GetIndCString 82h at
 * 1178:051F, 054F) in the edition's names.  The choice is the core's (g_menuSelection); a click on an answer clicks
 * its control (500 + i), a click on the chosen one the core's OK.  Nothing of the core is written.  Portable C; the
 * observer parts under CIV_OBSERVER.
 */
#ifndef CIV_PSNES_QUIZ_H
#define CIV_PSNES_QUIZ_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_pedia.h"

void psnes_quiz_reset(void);
void psnes_quiz_event(const ObsEvent *e);
void psnes_quiz_probe(const ObsProbe *p);
/* 1 while the quiz's dialog is the core's active window with its page read (the core's choice taken in) */
int psnes_quiz_ready(void);
const PsnesQuizModel *psnes_quiz_model(void);
uint32_t psnes_quiz_generation(void);
/* 1 while the page's text has lines to show before the core's turn: a key then pages it (psnes_quiz_key), else the
 * keys are the core's (its MenuZ, its wait) */
int psnes_quiz_paging(void);
/* the paging key vk: Up, Down, Page Up, Page Down move the lines, any other the next six or, after the last, the
 * answers (while the core's MenuZ runs) */
void psnes_quiz_key(unsigned vk);
/* a press on the page (PI_FRAME_SNES points): the arrow buttons scroll, an answer clicks its control (the chosen one
 * the core's OK), elsewhere the next lines or, at the end of the core's wait, its Return.  The events produced. */
int psnes_quiz_filter(const HostEvent *e, HostEvent *out, int max);
#endif
