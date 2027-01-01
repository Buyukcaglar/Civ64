/*
 * user.h - USER state of the Win16 emulation that the back ends and the harness read or reset
 * (portable C; prompt 5.5).  The API entries themselves are declared in w16_api.h.
 */
#ifndef CIV_USER_H
#define CIV_USER_H

#include <stdint.h>

/* forget every loaded cursor and the current cursor (a fresh VM) */
void w16_user_cursor_reset(void);
/* the cursor handle of the last SetCursor (0: none) */
uint16_t w16_current_cursor(void);

#endif /* CIV_USER_H */
