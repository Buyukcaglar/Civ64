/*
 * pdos_cursor.h - the DOS pointer for area A's cursor route (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 6.7, OPEN P21; DOS-PROFILE.md 2.5).  The Windows cursor the core sets
 * (its resource id: 129 normal, 133 GoTo, ...) picks the DOS pointer: the torch (E's shape ICON 7), the
 * GO arrow (ICON 2), none, or no pointer of its own (the game's cursor).  Area C's hidden rule (a DOS
 * intro or Birth timeline is live) overrides every row.  The shape's palette indices are converted
 * through the DAC of the frame presented (N: the N machine's; A: the play palette) and pdos_v8, alpha
 * 255 for every non-zero index.  Extension UX1 (the user's direction of 2026-10-15 about 14:03 UTC):
 * the image is the shape's own pixels on the N and the A frame alike (it was 2x on the A frame); the
 * back end draws each DOS pixel as a whole block at present_pointer_factors (scale.h: since UX1b
 * the mean of the Windows game cursor's pixel size and the size before UX1, a half up).
 *
 * pdos_cursor_update runs from advance and after events (never from frame, peek or the cursor
 * callback), so the pointer is a composition of what the callbacks set (7.4).  Portable C
 * (DESIGN.md 1).
 */
#ifndef PDOS_CURSOR_H
#define PDOS_CURSOR_H

#include <stdint.h>

typedef struct PdosCursorImg {
    int hidden;                      /* 1: no pointer (the callback returns 1 with argb NULL) */
    int16_t w, h, hx, hy;            /* size and hot spot in DOS pixels (the shape's own, UX1) */
    const uint32_t *argb;            /* w * h, 0xAARRGGBB, alpha 0 where the DOS pixel is 0, else 255 */
    uint32_t gen;                    /* changes when the image, the frame kind or the hidden state changes */
} PdosCursorImg;

/* the Windows cursor ids of DOS-PROFILE.md 2.5 */
enum {
    PDOS_CUR_NORMAL = 129, PDOS_CUR_SMALLMAP = 130, PDOS_CUR_MOVIE = 131, PDOS_CUR_BUSY = 132,
    PDOS_CUR_GOTO = 133, PDOS_CUR_HELP = 134, PDOS_CUR_SCROLL_FIRST = 136, PDOS_CUR_SCROLL_LAST = 143
};

void pdos_cursor_reset(void);
/* the core's cursor changed (OBS_CURSOR; the resource id, or the IDC number of a predefined one, 0
 * for none) */
void pdos_cursor_set_id(int id);
/* area C's pdos_seq_pointer_hidden() (C.11.5); the profile passes it after C's step */
void pdos_cursor_set_hidden_rule(int hidden);
/* recomputes the pointer for the frame kind presented; gen changes when it differs */
void pdos_cursor_update(void);
/* NULL: no pointer of its own (the game's cursor) */
const PdosCursorImg *pdos_cursor_current(void);

#endif /* PDOS_CURSOR_H */
