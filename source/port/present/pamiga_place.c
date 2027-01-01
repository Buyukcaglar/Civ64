#include <stdint.h>
#include "w16_obs.h"
#include "present.h"
#include "pamiga_place.h"
#include "pamiga_core.h"

int pamiga_place_dialog(PamigaCanvas *dst,const PamigaCanvas *parent,uint16_t hwnd,
                        int x,int y,int width,int height,int mode)
{
#if CIV_OBSERVER
    const PresentFrame *frame;
    W16qWnd window;
    int32_t sw=0,sh=0,left,top;
    if(!dst||!parent||!dst->pixels||!parent->pixels||width<=0||height<=0)return 0;
    if(!parent->map_frame)return 1;
    frame=pamiga_canvas_peek((PamigaCanvas *)parent);
    if(!frame||frame->w<1||frame->h<1||width>frame->w||height>frame->h)return 0;
    if(mode==PAMIGA_PLACE_MAP_ROOT) {
        /* Native play's map field is rooted at (80,8), the same logical map
         * origin used by DOS's newspaper rule. Its page therefore starts0,0. */
        return pamiga_canvas_capture_at(dst,parent,0,0);
    }
    if(!w16q_wnd(hwnd,&window)||!window.shown||window.wr.r<=window.wr.l||
       window.wr.b<=window.wr.t||!w16q_screen(&sw,&sh)||sw<1||sh<1)return 0;
    /* DOS's adaptive canvas centers the complete rendered element on its
     * core window (pdos_reskin.c:a_place_of/pdos_r_place_xy). Native play has
     * its own cell density and logical extent; map the same relative anchor.
     * Native frames bypass the separate windowless compositor (wl.c). */
    left=(int32_t)((int64_t)((window.wr.l+window.wr.r)/2)*frame->w/sw)-width/2;
    top=(int32_t)((int64_t)((window.wr.t+window.wr.b)/2)*frame->h/sh)-height/2;
    if(mode==PAMIGA_PLACE_STATUS) {
        int ok=0;uint16_t status=w16q_rd16((vptr_t)PA_g_statusWindowPort,&ok);W16qWnd w;
        /* DOS falls back to the dialog center when no live Status exists. */
        if(ok&&status&&w16q_wnd(status,&w)&&w.shown&&!(w.style&0x20000000u)) {
            W16Rect r=present_windowless()?w.cr:w.wr;
            if(r.r-r.l>=16&&r.b>r.t) {
                left=(int32_t)((int64_t)r.l*frame->w/sw);
                top=(int32_t)((int64_t)r.b*frame->h/sh)-height;
            }
        }
    } else if(mode!=PAMIGA_PLACE_WINDOW)return 0;
    if(left>frame->w-width)left=frame->w-width;
    if(top>frame->h-height)top=frame->h-height;
    if(left<0)left=0;if(top<0)top=0;
    if(present_native_panels()) {
        /* NW-10: under OS native windows the page's column and bar are host panels, off the client: the dialog
           stays on the map part */
        if(left<80&&frame->w-width>=80)left=80;
        if(top<8&&frame->h-height>=8)top=8;
    }
    return pamiga_canvas_capture_at(dst,parent,left-x,top-y);
#else
    (void)dst;(void)parent;(void)hwnd;(void)x;(void)y;(void)width;(void)height;(void)mode;
    return 0;
#endif
}
