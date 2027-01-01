/* DOS-equivalent dialog anchors in a native presentation canvas. */
#ifndef CIV_PAMIGA_PLACE_H
#define CIV_PAMIGA_PLACE_H
#include "pamiga_draw.h"
enum { PAMIGA_PLACE_WINDOW=0, PAMIGA_PLACE_STATUS=1, PAMIGA_PLACE_MAP_ROOT=2 };
/* Painting and hit coordinates stay local. For a map-backed parent, recapture
 * its full background with a page origin that places the complete box at its
 * DOS counterpart's anchor. Fixed scene parents retain their scene geometry.
 * Called only within guarded observer/draw callbacks; never writes core state. */
int pamiga_place_dialog(PamigaCanvas *dst,const PamigaCanvas *parent,uint16_t hwnd,
                        int x,int y,int width,int height,int mode);
#endif
