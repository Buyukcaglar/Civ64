/* Amiga main map, HUNK4 1e1f6/1e2a2 and HUNK32 53000.
 * Core text and sprite identities are observed, never inferred from pixels.
 * The shared map snapshot supplies Win16 semantics; all art is Amiga-owned. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "pamiga_clock.h"
#include "input.h"
#include "present.h"
#include "dos/pdos_charmap.h"
#include "pamiga_play.h"
#include "pamiga_profile.h"
#include "pamiga_fx.h"
#include "pamiga_core.h"

typedef struct Hud {
    uint8_t text[12][128];
    int lines, palace[9], research, warming, peace, civ, unit, valid;
    uint8_t icon[32][12], owner[32];
    int icons, overflow;
} Hud;
static Hud g_status, g_unit, g_pending_status, g_pending_unit;
static int g_status_open, g_unit_open, g_palace_open, g_palace_x;
static uint16_t g_bitmap;
static uint32_t g_generation;
static int g_press[2], g_ring[2];
static int g_menu_press[2];
static uint16_t g_menu_window[2];
static uint32_t g_menu_serial[2],g_menu_epoch;
#if CIV_OBSERVER
static int16_t g_press_x[2], g_press_y[2];
static uint16_t g_press_window[2];
#endif
static int g_blink, g_blink_civ, g_blink_unit;
static uint64_t g_blink_start;
static struct {int active,frame,civ,unit,dx,dy;uint8_t record[12];} g_move;
/* Semantic frames published only after the core's completed window copy.
 * kind1=lunge,2=15px impact,3=44px nuclear; coordinates are native world pixels. */
static struct {
    int combat,nuclear,pending,cell,kind,x,y,civ,unit,shown;
    int lunge,impact,cloud,dx,dy,origin_x,origin_y,impact_x,impact_y,map_x,map_y;
    uint64_t lunge_us,impact_us,cloud_us;
    uint8_t record[12];
} g_fx;
static int g_icon_open;
static struct {int command;uint16_t window;uint64_t expires;uint8_t keys[10];} g_hot;
/* unit ZF: the map layer's levels and factors (map/pmap.h) */
static int zoom_p(int level){int32_t p,q;pmap_zoom_ratio(level,&p,&q);return p;}
static int zoom_q(int level){int32_t p,q;pmap_zoom_ratio(level,&p,&q);return q;}
static int pixel_wrap(int n){int r=n%1280;return r<0?r+1280:r;}
/* Whole tiles of a camera row that may lie above the north pole (negative). */
static int fdiv16(int n){return n>=0?n/16:-((15-n)/16);}
static int floor16(int n){return 16*fdiv16(n);}
static int g_world_bounded;   /* PlayerKnowsAdvance(human, 8): the core's view stays inside the world */
/* The vertical range follows the core's SetMapViewOrigin 1208:213B, whose view the Windows and
 * DOS graphics show: with advance 8 the view stays inside the world (1208:21A2..21DB, the scroll
 * range of UpdateMapViewMetrics 1208:10C6); without it only the top row is limited, to -25..75
 * (1208:2200), so the view keeps its unit centred and shows black rows beyond a pole. */
static void camera_clamp(PamigaPlay *p,int level)
{
    int h=((p->canvas.height-8)*zoom_q(level)+zoom_p(level)-1)/zoom_p(level);
    p->camera_x=pixel_wrap(p->camera_x);
    if(h>800)p->camera_y=(800-h)/2;
    else if(!g_world_bounded) {
        if(p->camera_y<-25*16)p->camera_y=-25*16;
        if(p->camera_y>75*16)p->camera_y=75*16;
    } else {
        int bottom=800-h;
        /* The unscaled renderer starts on a whole tile. Keep the southern
         * limit on that grid too, so a partial viewport row cannot clip the
         * last unit; the unused pixels below the pole remain black. */
        if(level==0)bottom=(bottom+15)/16*16;
        if(p->camera_y<0)p->camera_y=0;
        if(p->camera_y>bottom)p->camera_y=bottom;
    }
}
int pamiga_play_hit(const PamigaPlay *p,int32_t hx,int32_t hy)
{
    int32_t x,y;
    return p&&p->valid&&!p->popup.active&&present_view_point(hx,hy,&x,&y)&&x>=80&&x<p->canvas.width&&y>=8&&y<p->canvas.height;
}
void pamiga_play_zoom(PamigaPlay *p,int level,int anchored,int32_t hx,int32_t hy)
{
    int old;int32_t x=0,y=0;
    if(!p||!p->valid||level<PMAP_ZOOM_OUT||level>PMAP_ZOOM_IN)return;old=p->zoom;
    if(old<PMAP_ZOOM_OUT||old>PMAP_ZOOM_IN)old=0;
    if(!anchored||!present_view_point(hx,hy,&x,&y)||x<80||y<8||x>=p->canvas.width||y>=p->canvas.height) {
        x=80+(p->canvas.width-80)/2;y=8+(p->canvas.height-8)/2;
    }
    p->camera_x+=(x-80)*zoom_q(old)/zoom_p(old)-(x-80)*zoom_q(level)/zoom_p(level);
    p->camera_y+=(y-8)*zoom_q(old)/zoom_p(old)-(y-8)*zoom_q(level)/zoom_p(level);
    if(level==0){p->camera_x=p->camera_x/16*16;p->camera_y=floor16(p->camera_y);}
    camera_clamp(p,level);p->camera_valid=1;p->zoom_pending=1;p->zoom=level;
}

/* unit ZF (pnative_zoom.h): the zoomed map's unscaled art as the last draw left it, and the clean page (without a
 * popup) whose map pixels were taken from it */
int pamiga_play_fine(const PamigaPlay *p,PNativeZoom *z)
{
    int32_t zp,zq;int i;
    if(!p||!p->valid||p->zoom==0||!p->field.pixels||!p->menu_base.pixels||
       p->menu_base.width!=p->canvas.width||p->menu_base.height!=p->canvas.height)return 0;
    pmap_zoom_ratio(p->zoom,&zp,&zq);
    z->field=p->field.pixels;z->field_w=p->field.width;z->field_h=p->field.height;
    z->page=p->menu_base.pixels;z->page_w=p->canvas.width;z->page_h=p->canvas.height;
    z->map_x=80;z->map_y=8;z->x0=p->fine_x;z->y0=p->fine_y;z->zp=zp;z->zq=zq;
    for(i=0;i<256;i++)z->pal[i]=(uint32_t)p->canvas.rgb[3*i]<<16|(uint32_t)p->canvas.rgb[3*i+1]<<8|p->canvas.rgb[3*i+2];
    return 1;
}

int pamiga_play_init(PamigaPlay *p, const PamigaAssets *assets)
{
    if (p == NULL) return 0;
    memset(p, 0, sizeof *p);
    p->active_unit = -1;
    if (!pamiga_map_art_init(&p->art, assets) || !pamiga_canvas_init(&p->canvas, 1360, 808) ||
        !pamiga_canvas_init(&p->sidebar, 80, 200)||!pamiga_canvas_init(&p->field,1472,864)) {
        pamiga_play_free(p); return 0;
    }
    (void)pamiga_canvas_resize(&p->canvas,320,200);
    pamiga_canvas_palette(&p->canvas, p->art.palette->rgb);
    return 1;
}
void pamiga_play_free(PamigaPlay *p)
{
    if (p == NULL) return;
    pamiga_canvas_free(&p->canvas); pamiga_canvas_free(&p->sidebar);pamiga_canvas_free(&p->field);
    pamiga_canvas_free(&p->menu_base);
    memset(p, 0, sizeof *p);
}
static void hud_clear(Hud *h)
{
    int i;
    memset(h, 0, sizeof *h); h->research = h->warming = -1; h->unit = -1;
    for (i = 0; i < 9; i++) h->palace[i] = -1;
}
void pamiga_play_reset(void)
{
    hud_clear(&g_status); hud_clear(&g_unit); hud_clear(&g_pending_status); hud_clear(&g_pending_unit);
    g_status_open = g_unit_open = g_palace_open = g_palace_x = 0; g_bitmap = 0;
    g_generation = 1; memset(g_press, 0, sizeof g_press); memset(g_ring, 0, sizeof g_ring);
    memset(g_menu_press, 0, sizeof g_menu_press);
    memset(g_menu_window,0,sizeof g_menu_window);memset(g_menu_serial,0,sizeof g_menu_serial);g_menu_epoch=0;
    g_blink = 0; g_blink_civ = g_blink_unit = -1; g_blink_start = 0;
    g_icon_open = 0;memset(&g_fx,0,sizeof g_fx);
    memset(&g_move,0,sizeof g_move);
    memset(&g_hot,0,sizeof g_hot);
    g_world_bounded = 0;
}
#if CIV_OBSERVER
static int arg(const ObsProbe *p, unsigned i)
{
    return core_word((p->arg_base & 0xffff0000u) | ((p->arg_base + 2u*i) & 65535u), NULL);
}
static int wrap(int x) { return (x % 80 + 80) % 80; }
static int handle_index(uint16_t handle, uint32_t table, unsigned count)
{
    unsigned i;
    for (i = 0; i < count; i++) if ((uint16_t)core_word(table + 2u*i, NULL) == handle) return (int)i;
    return -1;
}
static void effect_clock(uint64_t now)
{
    int kind=0,cell=0,x=g_fx.x,y=g_fx.y;
    if(g_fx.cloud) {
        uint64_t frame=pamiga_fx_ticks(now,g_fx.cloud_us)/5u;
        if(frame<35){kind=3;cell=frame<28?(int)frame:21+(int)(frame-28);x=16*g_fx.map_x-14;y=16*g_fx.map_y-14;}
    } else if(g_fx.impact) {
        uint64_t frame=pamiga_fx_ticks(now,g_fx.impact_us)/4u;
        if(frame<8){kind=2;cell=(int)frame;x=g_fx.impact_x;y=g_fx.impact_y;}
    } else if(g_fx.lunge) {
        uint64_t frame=pamiga_fx_ticks(now,g_fx.lunge_us)/2u;
        if(frame<11){kind=1;x=pixel_wrap(g_fx.origin_x+(int)frame*g_fx.dx);y=g_fx.origin_y+(int)frame*g_fx.dy;}
    }
    if(kind!=g_fx.kind||cell!=g_fx.cell||x!=g_fx.x||y!=g_fx.y)g_generation++;
    g_fx.kind=kind;g_fx.cell=cell;g_fx.x=x;g_fx.y=y;
    if(!g_fx.combat&&!kind)g_fx.shown=0;
}
static int allowed(PamigaPlay *play, PmapView const *view)
{
    W16qWnd map;
    int popup = pamiga_popup_read(&play->popup, play->art.assets, view->hwnd);
    uint16_t h = w16q_active();
    if (view->gen == 0 || !w16q_wnd(view->hwnd, &map) || !map.shown || !map.enabled ||
        (map.style & 0x20000000u) || popup < 0) return 0;
    if (popup) return 1;
    /* Unrepresented dialogs/windows retain their original frame and input. */
    if (h == 0 || h == view->hwnd) return 1;
    if (h == (uint16_t)core_word(PA_g_statusWindowPort, NULL) || h == (uint16_t)core_word(PA_g_worldMapWindowPort, NULL)) return 1;
    return 0;
}
static void text(PamigaPlay *p, int x, int y, const uint8_t *s, unsigned pen)
{
    uint32_t n = 0;
    while (n < 127 && s[n] != 0) n++;
    pamiga_canvas_text(&p->sidebar, pamiga_assets_font(p->art.assets, 1),
                       (int16_t)x, (int16_t)y, s, n, (uint8_t)pen, 0, 0);
}
static void panel(PamigaPlay *p, int y, int height)
{
    int x, dy;
    for (dy = 0; dy < height; dy += 16) for (x = 0; x < 80; x += 32)
        pamiga_canvas_image(&p->sidebar, p->art.background, 288, 120,
                            (int16_t)(80-x < 32 ? 80-x : 32), (int16_t)(height-dy < 16 ? height-dy : 16),
                            (int16_t)x, (int16_t)(y+dy), PAMIGA_BLIT_OPAQUE);
    pamiga_canvas_fill(&p->sidebar, 0, (int16_t)y, 80, 1, 8);
    pamiga_canvas_fill(&p->sidebar, 79, (int16_t)y, 1, (int16_t)height, 8);
    pamiga_canvas_fill(&p->sidebar, 0, (int16_t)(y+height-1), 80, 1, 15);
    pamiga_canvas_fill(&p->sidebar, 0, (int16_t)y, 1, (int16_t)height, 15);
}
#endif
void pamiga_play_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    const ObsDraw *d;
    Hud *h;
    uint8_t raw[128];
    uint32_t n;
    if(e&&e->type==OBS_MENU_TRACK) {
        int i;g_menu_epoch++;
        /* A fresh bar down precedes the loop's start event. Bind it once;
           a closed/reopened loop must never inherit that physical gesture. */
        if(e->u.menu.item==1)for(i=0;i<2;i++)
            if(g_press[i]==2&&g_menu_press[i]&&g_menu_window[i]==e->hwnd&&!g_menu_serial[i])
                g_menu_serial[i]=g_menu_epoch;
    }
    if (e == NULL || e->type != OBS_DRAW || (d = e->u.draw) == NULL ||
        (d->op != OBS_OP_TEXTOUT && d->op != OBS_OP_DRAWTEXT) || d->screen ||
        (g_bitmap && d->hbmp != g_bitmap)) return;
    h = g_unit_open ? &g_pending_unit : g_status_open ? &g_pending_status : NULL;
    if (h == NULL || g_icon_open || h->lines >= (g_unit_open ? 12 : 3)) return;
    n = d->text_len < 127 ? d->text_len : 127;
    n = w16q_read(d->text_vptr, raw, n);
    if (g_unit_open && n == 1 && raw[0] == '+') { h->overflow = 1; return; }
    (void)pdos_fold(raw, n, h->text[h->lines++], 128);
#else
    (void)e;
#endif
}
void pamiga_play_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if(p->id==OBS_P_ResolveCombat) {
        if(p->phase==OBS_ENTER) {
            int civ=arg(p,0),unit=arg(p,1),dciv=arg(p,2),dunit=arg(p,3);uint8_t defender[12];
            memset(&g_fx,0,sizeof g_fx);g_fx.combat=1;
            g_fx.civ=-1;
            if(arg(p,4)&&civ>=0&&civ<8&&unit>=0&&unit<128&&
               w16q_read((vptr_t)(PA_g_units+1536u*(unsigned)civ+12u*(unsigned)unit),g_fx.record,12)==12&&
               g_fx.record[1]<80&&g_fx.record[2]<50&&g_fx.record[3]<28) {
                g_fx.civ=civ;g_fx.unit=unit;
                /* Combat draws the bare unit brush, without orders/stack. */
                g_fx.record[0]=0;g_fx.record[6]=g_fx.record[10]=255;
                if(dciv>=0&&dciv<8&&dunit>=0&&dunit<128&&
                   w16q_read((vptr_t)(PA_g_units+1536u*(unsigned)dciv+12u*(unsigned)dunit),defender,12)==12&&
                   defender[1]<80&&defender[2]<50) {
                    int dx=(int)defender[1]-g_fx.record[1],dy=(int)defender[2]-g_fx.record[2];
                    g_fx.dx=(dx>0)-(dx<0);g_fx.dy=(dy>0)-(dy<0);
                    if(dx==79||dx==-79)g_fx.dx=-g_fx.dx;
                }
            }
        } else {OBS_AT_EXIT(OBS_P_ResolveCombat);g_fx.combat=g_fx.pending=0;if(!g_fx.impact)g_fx.lunge=0;g_generation++;}
    }
    if(p->id==OBS_P_AnimateNuclearExplosion) {
        if(p->phase==OBS_ENTER){memset(&g_fx,0,sizeof g_fx);g_fx.nuclear=1;g_fx.map_x=arg(p,0);g_fx.map_y=arg(p,1);}
        else {OBS_AT_EXIT(OBS_P_AnimateNuclearExplosion);g_fx.nuclear=g_fx.cloud=0;g_fx.kind=g_fx.pending=0;g_generation++;}
    }
    if(g_fx.nuclear&&p->id==OBS_P_PlaySoundEffect&&p->phase==OBS_ENTER&&p->ra==0x11b80cd5u&&
       g_fx.map_x>=0&&g_fx.map_x<80&&g_fx.map_y>=0&&g_fx.map_y<50) {
        /* Start with the existing sound call, before the Windows170-tick
         * sound wait. GetTickCount already advances presentation while it spins. */
        g_fx.cloud=1;g_fx.cloud_us=p->t_us;g_generation++;
    }
    if(p->id==OBS_P_DrawTile&&p->phase==OBS_ENTER) {
        if(g_fx.combat&&p->ra==0x1050093fu&&g_fx.civ>=0)g_fx.pending=1;
        else if(g_fx.combat&&p->ra==0x10500aefu) {
            int index=handle_index((uint16_t)arg(p,0),PA_g_mapSprites,40);
            if(index>=32&&index<40)g_fx.pending=2;
        }
    }
    if(p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT) {
        if(g_fx.pending&&((g_fx.pending==1&&p->ra==0x1050095du)||
           (g_fx.pending==2&&p->ra==0x10500b0du))) {
            uint32_t rect=w16q_arg32(p,6);int okx=1,oky=1;
            int x=(int16_t)w16q_rd16((vptr_t)rect,&okx);
            int y=(int16_t)w16q_rd16((vptr_t)((rect&0xffff0000u)|((rect+2u)&65535u)),&oky);
            const PmapView *v=pmap_view_current();
            OBS_AT_EXIT(OBS_P_CopyPortToWindow);
            if(rect&&okx&&oky&&v->gen) {
                int inset=g_fx.pending==1?2:0;
                x=pixel_wrap((v->xv+x+inset)/2);y=(v->yv+y+inset)/2;
                if(g_fx.pending==1&&!g_fx.lunge) {
                    g_fx.origin_x=x;g_fx.origin_y=y;g_fx.lunge=1;g_fx.lunge_us=p->t_us;
                } else if(g_fx.pending==2&&!g_fx.impact) {
                    /* The actual core's chosen target is authoritative. No
                     * winner/RNG calculation is repeated by presentation. */
                    g_fx.impact_x=x;g_fx.impact_y=y;g_fx.impact=1;g_fx.impact_us=p->t_us;
                }
                g_fx.shown=1;g_generation++;
            }
            g_fx.pending=0;
        } else if(g_fx.combat&&(p->ra==0x10500998u||p->ra==0x10500b48u)) {
            OBS_AT_EXIT(OBS_P_CopyPortToWindow);
        }
    }
    if(p->id==OBS_P_AnimateUnitMove) {
        if(p->phase==OBS_ENTER) {
            int civ=arg(p,0),unit=arg(p,1),dir=arg(p,2);g_move.active=0;g_move.frame=-1;
            if(civ>=0&&civ<8&&unit>=0&&unit<128&&dir>=0&&dir<=8&&
               w16q_read((vptr_t)(PA_g_units+1536u*(unsigned)civ+12u*(unsigned)unit),g_move.record,12)==12) {
                int okx=1,oky=1;int dx=(int16_t)w16q_rd16((vptr_t)(PA_g_dirDX+2u*(unsigned)dir),&okx);
                int dy=(int16_t)w16q_rd16((vptr_t)(PA_g_dirDY+2u*(unsigned)dir),&oky);
                if(okx&&oky&&g_move.record[1]<80&&g_move.record[2]<50&&g_move.record[3]<28&&dx>=-1&&dx<=1&&dy>=-1&&dy<=1) {
                    g_move.active=1;g_move.civ=civ;g_move.unit=unit;g_move.dx=dx;g_move.dy=dy;
                }
            }
        } else {OBS_AT_EXIT(OBS_P_AnimateUnitMove);g_move.active=0;g_generation++;}
    }
    if(g_move.active&&p->id==OBS_P_CopyPortToWindow&&p->phase==OBS_EXIT&&p->ra==0x11c02f65u&&
       w16q_arg32(p,0)==PA_g_offscreenPort&&w16q_arg32(p,2)==PA_g_mapWindowPort) {
        OBS_AT_EXIT(OBS_P_CopyPortToWindow);if(g_move.frame<8)g_move.frame++;g_generation++;
    }
    if (p->phase == OBS_ENTER) {
        if (p->id == OBS_P_DrawUnitAt && g_unit_open) {
            int civ = arg(p, 0), unit = arg(p, 1), i = g_pending_unit.icons;
            g_icon_open++;
            if (civ >= 0 && civ < 8 && unit >= 0 && unit < 128 && i < 32 &&
                w16q_read((vptr_t)(PA_g_units+1536u*(unsigned)civ+12u*(unsigned)unit),
                          g_pending_unit.icon[i], 12) == 12) {
                g_pending_unit.owner[i] = (uint8_t)civ; g_pending_unit.icons++;
            } else g_pending_unit.overflow = 1;
        } else if (p->id == OBS_P_BlinkActiveUnitUntilInput) {
            g_blink_civ = arg(p, 0); g_blink_unit = arg(p, 1);
            g_blink = g_blink_civ >= 0 && g_blink_civ < 8 && g_blink_unit >= 0 && g_blink_unit <= 128;
            g_blink_start = p->t_us; g_generation++;
        } else if (p->id == OBS_P_DrawStatusCivPanels) {
            hud_clear(&g_pending_status); g_status_open++; g_bitmap = (uint16_t)core_word(0x12d8459au, NULL);
        } else if (p->id == OBS_P_DrawUnitInfoPanel) {
            hud_clear(&g_pending_unit); g_unit_open++; g_pending_unit.civ = arg(p, 0);
            g_pending_unit.unit = arg(p, 1); g_bitmap = (uint16_t)core_word(0x12d8459au, NULL);
        } else if (p->id == OBS_P_DrawMiniPalace) { g_palace_open++; g_palace_x = arg(p, 2); }
        else if (p->id == OBS_P_DrawTile && g_status_open && !g_unit_open) {
            uint16_t handle = (uint16_t)arg(p, 0);
            if (handle == 0) return;
            if (g_palace_open) {
                int x = arg(p, 3), slot = (x-g_palace_x)/14;
                if (x >= g_palace_x && slot < 9)
                    g_pending_status.palace[slot] = handle_index(handle, PA_g_miniPalaceShapes, 60);
            } else {
                int index = handle_index(handle, PA_g_statusIconShapes, 8);
                if (index >= 0 && index < 4) g_pending_status.research = index;
                else if (index >= 4) g_pending_status.warming = index-4;
            }
        }
    } else if (p->phase == OBS_EXIT) {
        if (p->id == OBS_P_DrawUnitAt && g_icon_open) g_icon_open--;
        else if (p->id == OBS_P_BlinkActiveUnitUntilInput) { g_blink = 0; g_generation++; }
        else if (p->id == OBS_P_DrawStatusCivPanels) {
            if (g_status_open) g_status_open--;
            g_pending_status.peace = core_word(PA_g_peaceTurns, NULL); g_pending_status.valid = 1;
            g_status = g_pending_status; g_generation++;
        } else if (p->id == OBS_P_DrawUnitInfoPanel) {
            if (g_unit_open) g_unit_open--;
            g_pending_unit.valid = 1; g_unit = g_pending_unit; g_generation++;
        } else if (p->id == OBS_P_DrawMiniPalace && g_palace_open) g_palace_open--;
    }
#else
    (void)p;
#endif
}
int pamiga_play_draw(PamigaPlay *p, uint64_t now)
{
#if CIV_OBSERVER
    const PmapSrc *s = pmap_src_current();
    const PmapView *v = pmap_view_current();
    PmapSrc initial_source;
    static const unsigned labels[5] = {0x158,0x15e,0x166,0x170,0x178};
    int x, y, i, visit, square = 0, label_count = 0,columns,rows,count;
    int level=pmap_level(),zp,zq,source_w,source_h,pad,scaled,offset_x,offset_y,view_columns,view_rows;
    int viewport_changed,had_camera,focus_civ=-1,focus_unit=-1;
    PamigaCanvas *map;
    int32_t width=320,height=200;
    struct { int name, x, y; } city_labels[128];
    uint64_t phase = g_blink && now >= g_blink_start ? (now-g_blink_start)/200000u : 0;
    if (p == NULL || p->canvas.pixels == NULL || !s->gen || !allowed(p, v)) { if (p) p->valid = 0; return 0; }
    /* WdwMapOpen establishes geometry but not g_mapViewerCivMask. A wide
       first viewport can skip CenterMapViewOn/SetMapViewAndRedraw, the latter
       being the first human-mask writer. Only this completed constructor view
       may use the known human viewer locally until a nonzero core viewer mask
       is observed. Keep the actual fog bits, snapshot and core state untouched. */
    if(v->constructor_initial&&!s->viewer_mask&&s->human>0&&s->human<8&&
       !s->reveal&&!s->draw_mode&&!s->city_mode) {
        initial_source=*s;initial_source.viewer_mask=(int16_t)(1u<<(unsigned)s->human);s=&initial_source;
    }
    effect_clock(now);
    g_world_bounded=s->human>0&&s->human<8&&(core_word(PA_g_civKnownAdvances+10u*(unsigned)s->human, NULL)&256);
    (void)present_amiga_game_size(&width,&height);
    if(p->canvas.width!=width||p->canvas.height!=height) {
        if(!pamiga_canvas_resize(&p->canvas,(unsigned)width,(unsigned)height))return 0;
        p->valid=0;p->camera_valid=0;
    }
    if(level<PMAP_ZOOM_OUT||level>PMAP_ZOOM_IN)level=0;zp=zoom_p(level);zq=zoom_q(level);
    source_w=((p->canvas.width-80)*zq+zp-1)/zp;source_h=((p->canvas.height-8)*zq+zp-1)/zp;
    view_columns=(source_w+15)/16;view_rows=(source_h+15)/16;
    if(p->valid&&p->zoom!=level&&!p->zoom_pending)pamiga_play_zoom(p,level,0,0,0);
    if (p->valid && p->source_generation == s->gen && p->view_generation == v->gen &&
        p->hud_generation == g_generation && p->phase == phase && p->popup_generation == p->popup.generation&&p->zoom==level&&!p->zoom_pending) return 1;
    /* A new publication of the same core view must not undo native framing.
       Only a real core pan/resize changes its anchor. Zoom stays host-owned. */
    viewport_changed=!p->camera_valid||p->core_width!=v->cw||p->core_height!=v->ch;
    had_camera=p->camera_valid;
    if (!p->camera_valid||(!p->zoom_pending&&(viewport_changed||p->core_x!=v->xv||p->core_y!=v->yv))) {
        p->camera_x=(v->xv+v->cw/2)/2-source_w/2;
        p->camera_y=(v->yv+v->ch/2)/2-source_h/2;
        if(level==0){p->camera_x=p->camera_x/16*16;p->camera_y=floor16(p->camera_y);}
        p->camera_valid=1;
    }
    /* MODERN-49 (the user's report of 2026-11-12: "could not scroll up or down" in a maximized window): zoomed in,
       the page shows fewer rows than the game's view, whose centre stays within (ch/2, 1600-ch/2) when its origin is
       limited (SetMapViewOrigin with advance 8), so following that centre left the rows near either pole out of
       reach. The game's own setting of its view (a click on a square, C, a World Map click, the unit's centring)
       centres the camera on the square it asked for, moved or not, as the zoom layer does (extension MZI,
       pmap_centre_square); then the world's limits. The first frame still keeps the core's view. */
    if(had_camera&&level>0&&v->req!=p->core_req) {
        p->camera_x=16*v->req_col+8-source_w/2;
        p->camera_y=16*v->req_row+8-source_h/2;
    }
    p->core_req=v->req;
    camera_clamp(p,level);p->left=p->camera_x/16;p->top=fdiv16(p->camera_y);
    /* The initial unit panel is complete before advice/Blink starts. Use that
       observed selection too; never wait for a key to make its unit visible. */
    if(g_blink){focus_civ=g_blink_civ;focus_unit=g_blink_unit;}
    else if(g_unit.valid){focus_civ=g_unit.civ;focus_unit=g_unit.unit;}
    if (focus_civ == s->human && focus_unit>=0 && focus_unit<128 &&
        (viewport_changed||p->active_unit!=128*focus_civ+focus_unit)) {
        const uint8_t *active = s->unit(s,focus_civ,focus_unit);
        if(active[1]<80&&active[2]<50&&active[3]<28) {
            int dx=pixel_wrap(16*active[1]-p->camera_x),dy=16*active[2]-p->camera_y;
            /* Ceiling tile counts admit clipped edge sprites. Require the
               whole cell in source pixels, including at wrapped map edges.
               Only a unit outside the view re-centres it: the first frame
               keeps the core's own view, as the Windows and DOS graphics. */
            if(dx+16>source_w||dy<0||dy+16>source_h) {
                p->camera_x=16*active[1]+8-source_w/2;p->camera_y=16*active[2]+8-source_h/2;
                if(level==0){p->camera_x=pixel_wrap(p->camera_x+8)/16*16;p->camera_y=floor16(p->camera_y+8);}
                camera_clamp(p,level);p->left=p->camera_x/16;p->top=fdiv16(p->camera_y);
            }
            p->active_unit=128*focus_civ+focus_unit;
        }
    }
    p->minimap_left = wrap(p->left+(view_columns==15&&view_rows==12?-32:view_columns/2-40));
    p->minimap_top = p->top+(view_columns==15&&view_rows==12?-19:view_rows/2-25);
    if (s->human > 0 && s->human < 8 && (core_word(PA_g_civKnownAdvances + 10u*(unsigned)s->human, NULL) & 256)) p->minimap_top = 0;
    pamiga_canvas_fill(&p->canvas, 0, 0, p->canvas.width, p->canvas.height, 0);
    for(y=200;y<p->canvas.height;y+=16)for(x=0;x<80;x+=32)
        pamiga_canvas_image(&p->canvas,p->art.background,288,120,(int16_t)(80-x<32?80-x:32),
            (int16_t)(p->canvas.height-y<16?p->canvas.height-y:16),(int16_t)x,(int16_t)y,PAMIGA_BLIT_OPAQUE);
    panel(p, 58, 39); panel(p, 97, 103);
    pamiga_canvas_fill(&p->sidebar, 3, 60, 74, 11, 11);
    pamiga_canvas_fill(&p->sidebar, 3, 71, 74, 1, 2);
    for (i = 0; i < 9; i++) if (g_status.palace[i] >= 0) {
        int shape = g_status.palace[i];
        pamiga_canvas_image(&p->sidebar, p->art.sprites, (int16_t)(160+7*(shape%20)),
                            (int16_t)(16*(shape/20)), 7, 15, (int16_t)(8+7*i), 57, PAMIGA_BLIT_ZERO);
    }
    if (g_status.peace > 1) pamiga_canvas_fill(&p->sidebar, 3, 60,
                                             (int16_t)(g_status.peace > 30 ? 60 : 2*g_status.peace), 2, 15);
    for (i = 0; i < g_status.lines; i++) text(p, 2, 73+8*i, g_status.text[i], 0);
    if (g_status.research >= 0) pamiga_canvas_image(&p->sidebar, p->art.background,
        (int16_t)(160+8*g_status.research), 120, 8, 8, 48, 80, PAMIGA_BLIT_OPAQUE);
    if (g_status.warming >= 0) pamiga_canvas_image(&p->sidebar, p->art.background,
        (int16_t)(160+8*g_status.warming), 128, 8, 8, 56, 80, PAMIGA_BLIT_OPAQUE);
    if (g_unit.unit == 128) {
        text(p, 4, 124, (const uint8_t *)"End of Turn", g_blink && !(phase & 1u) ? 7 : 0);
        /* drawn bottom line first: the literals in the DOS game's string-table order put a DOS run into the
         * clang builds' string section (nodos.py, macOS 1.3); the two lines do not overlap */
        text(p, 4, 144, (const uint8_t *)"to continue", 0);
        text(p, 4, 136, (const uint8_t *)"Press Enter", 0);
    } else for (i = 0; i < g_unit.lines; i++)
        text(p, strcmp((const char *)g_unit.text[i], "Veteran") == 0 ? 8 : 4, 99+8*i, g_unit.text[i], 0);
    y = 99+8*g_unit.lines+4;
    for (i = 0; i < g_unit.icons && y+16*(i/4) < 184; i++)
        pamiga_map_unit_record(&p->art, &p->sidebar, s, g_unit.owner[i], g_unit.icon[i],
                                (int16_t)(8+16*(i%4)), (int16_t)(y+16*(i/4)));
    if (i < g_unit.icons || g_unit.overflow) text(p, 74, 192, (const uint8_t *)"+", 0);
    pamiga_canvas_copy(&p->canvas, &p->sidebar, 0, 58, 80, 142, 0, 58);
    for (i = 0; i < 5; i++) {
        uint32_t n;
        const uint8_t *label = pamiga_assets_string(p->art.assets, 4, labels[i], &n);
        if (label) pamiga_canvas_text(&p->canvas, pamiga_assets_font(p->art.assets, 1),
                                      (int16_t)pamiga_bar_origin(i), 1, label, n, 15, 0, 0);
    }
    scaled=level!=0;pad=scaled?1:0;offset_x=scaled?p->camera_x%16:0;offset_y=scaled?p->camera_y-floor16(p->camera_y):0;
    columns=(source_w+offset_x+15)/16+2*pad;rows=(source_h+offset_y+15)/16+2*pad;
    map=scaled?&p->field:&p->canvas;
    if(scaled) {
        if(!pamiga_canvas_resize(map,(unsigned)(80+16*columns),(unsigned)(8+16*rows)))return 0;
        pamiga_canvas_palette(map,p->canvas.rgb);pamiga_canvas_fill(map,0,0,map->width,map->height,0);
    }
    /* Native 5305c..53156 uses this permutation with a RandomBelow(256)
       start. Fixed local zero preserves simulation RNG; exact native overlap
       order is therefore a documented presentation adaptation. */
    count=columns==15&&rows==12?256:columns*rows;
    for (visit = 0; visit < count; visit++, square = (5*square+1)&255) {
        int wx, wy, civ = 0, unit, city;
        int16_t sx, sy;
        x = count==256&&columns==15&&rows==12?square&15:visit%columns;
        y = count==256&&columns==15&&rows==12?square>>4:visit/columns;
        if (x >= columns || y >= rows) continue;
        wx = wrap(p->left+x-pad); wy = p->top+y-pad;
        sx = (int16_t)(80+16*x); sy = (int16_t)(8+16*y);
        if (wy<0||wy>=50||(!s->reveal && !(s->vis(s, wx*50+wy) & s->viewer_mask))) {
            pamiga_canvas_fill(map, sx, sy, 16, 16, 0); continue;
        }
        pamiga_map_tile(&p->art, map, s, wx, wy, sx, sy);
        unit = mw_top_unit(s, wx, wy, &civ);
        if((g_move.active&&g_move.frame>=0&&wx==g_move.record[1]&&wy==g_move.record[2])||
           (g_fx.kind==1&&wx==g_fx.record[1]&&wy==g_fx.record[2])) {
            int moving=g_move.active&&g_move.frame>=0;
            civ=moving?g_move.civ:g_fx.civ;
            unit=moving?(int8_t)g_move.record[10]:(int8_t)s->unit(s,civ,g_fx.unit)[10];
            if(unit==(moving?g_move.unit:g_fx.unit)||unit<0||unit>=128)unit=-1;
            if(unit>=0) {
                unsigned type=s->unit(s,civ,unit)[3];
                if(type>=28||(mw_terrain(s,wx,wy)==10&&s->unit_types[type*22u+2u]!=2))unit=-1;
            }
        }
        if (g_blink && g_blink_unit < 128) {
            const uint8_t *active = s->unit(s, g_blink_civ, g_blink_unit);
            if (active[1] == wx && active[2] == wy) {
                unit = (phase & 1u) ? g_blink_unit : -1; civ = g_blink_civ;
            }
        }
        if (unit >= 0) pamiga_map_unit(&p->art, map, s, civ, unit, sx, sy);
        if (label_count >= 128 || !(mw_known(s, wx, wy)&1)) continue;
        city = mw_city_at(s, wx, wy);
        if (city >= 0) {
            const uint8_t *r = s->city(s, city);
            if (r[11] == s->human || s->reveal || r[8]) {
                /* City.nameIndex is U8 at16h;17h starts tradeRoutes. */
                city_labels[label_count].name = r[22];
                city_labels[label_count].x = sx; city_labels[label_count++].y = sy;
            }
        }
    }
    if(g_move.active&&g_move.frame>=0) {
        int wx=g_move.record[1],wy=g_move.record[2],col=wrap(wx-p->left)+pad,row=wy-p->top+pad;
        if(col<columns&&row>=0&&row<rows&&(s->reveal||(s->vis(s,wx*50+wy)&s->viewer_mask))) {
            int dx=80+16*col+2*g_move.frame*g_move.dx,dy=8+16*row+2*g_move.frame*g_move.dy;
            /* Keep partial edge sprites inside the map, never over the HUD. */
            if(dx>=80&&dy>=8)pamiga_map_unit_record(&p->art,map,s,g_move.civ,g_move.record,(int16_t)dx,(int16_t)dy);
        }
    }
    for (i = 0; i < label_count; i++) pamiga_map_label(&p->art, map,
        s->name(s, city_labels[i].name), (int16_t)city_labels[i].x, (int16_t)city_labels[i].y);
    if(g_fx.kind) {
        int dx=pixel_wrap(g_fx.x-16*p->left),dy=g_fx.y-16*p->top;
        int size=g_fx.kind==3?44:15;
        const AmigaImage *im=g_fx.kind==3?pamiga_assets_image(p->art.assets,"nuke1.pic"):p->art.sprites;
        if(dx>1280-size)dx-=1280;
        dx+=80+16*pad;dy+=8+16*pad;
        /* Native B2A98..B2AEA keeps the nuclear brush inside the map. */
        if(g_fx.kind==3) {
            int minx=80+16*pad+offset_x,miny=8+16*pad+offset_y;
            if(dx<minx)dx=minx;if(dx>minx+source_w-size)dx=minx+source_w-size;
            if(dy<miny)dy=miny;if(dy>miny+source_h-size)dy=miny+source_h-size;
        }
        if(g_fx.kind==1) {
            if(dx>=80&&dy>=8)pamiga_map_unit_record(&p->art,map,s,g_fx.civ,g_fx.record,(int16_t)(dx+1),(int16_t)(dy+1));
        } else if(im) {
            int sx=g_fx.kind==3?1+45*(g_fx.cell%7):1+16*g_fx.cell;
            int sy=g_fx.kind==3?1+45*(g_fx.cell/7):97;
            /* Clip partial impacts to the map, including the left/top edges. */
            int w=size,h=size;if(dx<80){sx+=80-dx;w-=80-dx;dx=80;}if(dy<8){sy+=8-dy;h-=8-dy;dy=8;}
            if(w>0&&h>0)pamiga_canvas_image(map,im,(int16_t)sx,(int16_t)sy,(int16_t)w,(int16_t)h,(int16_t)dx,(int16_t)dy,PAMIGA_BLIT_ZERO);
        }
    }
    if(scaled) {
        int sx0=80+16+offset_x,sy0=8+16+offset_y;
        p->fine_x=sx0;p->fine_y=sy0;
        for(y=8;y<p->canvas.height;y++)for(x=80;x<p->canvas.width;x++)
            p->canvas.pixels[(unsigned)y*p->canvas.width+(unsigned)x]=map->pixels[(unsigned)(sy0+(y-8)*zq/zp)*map->width+(unsigned)(sx0+(x-80)*zq/zp)];
        {PresentRect r={80,8,p->canvas.width,p->canvas.height};present_rect_union(&p->canvas.dirty,&r);}
    }
    for (y = 0; y < 50; y++) for (x = 0; x < 80; x++) {
        int wx = wrap(p->minimap_left+x), wy = p->minimap_top+y, colour = 0;
        if (wy >= 0 && wy < 50 && (s->reveal || (s->vis(s, wx*50+wy) & s->viewer_mask))) {
            int city = mw_city_at(s, wx, wy);
            colour = mw_terrain(s, wx, wy) == 10 ? 1 : 2;
            if (city >= 0) {
                const uint8_t *r = s->city(s, city);
                unsigned owner = r[11];
                if (owner < 8 && (owner == (unsigned)s->human || r[8])) colour = p->art.primary[owner];
            }
            if (g_blink && g_blink_unit < 128 && !(phase & 1u)) {
                const uint8_t *active = s->unit(s, g_blink_civ, g_blink_unit);
                if (active[1] == wx && active[2] == wy) colour = 15;
            }
        }
        pamiga_canvas_fill(&p->canvas, (int16_t)x, (int16_t)(8+y), 1, 1, (uint8_t)colour);
    }
    pamiga_canvas_fill(&p->canvas, 0, 8, 80, 1, 8);
    pamiga_canvas_fill(&p->canvas, 79, 8, 1, 50, 8);
    pamiga_canvas_fill(&p->canvas, 0, 57, 80, 1, 15);
    pamiga_canvas_fill(&p->canvas, 0, 8, 1, 50, 15);
    if(view_columns==15&&view_rows==12) {
        for(y=0;y<=10;y++)for(x=0;x<=17;x++)if(x==0||x==17||y==0||y==10) {
            int sy=p->top-p->minimap_top+7+y;
            if(sy>=8&&sy<58)pamiga_canvas_fill(&p->canvas,(int16_t)(31+x),(int16_t)sy,1,1,15);
        }
    } else for(y=0;y<50;y++)for(x=0;x<80;x++) {
        int col=wrap(p->minimap_left+x-p->left),row=p->minimap_top+y-p->top;
        if(col<view_columns&&row>=0&&row<view_rows&&(col==0||col==view_columns-1||row==0||row==view_rows-1))
            pamiga_canvas_fill(&p->canvas,(int16_t)x,(int16_t)(8+y),1,1,15);
    }
    p->canvas.map_frame=1;
    p->source_generation = s->gen; p->view_generation = v->gen;
    p->core_x=v->xv;p->core_y=v->yv;p->core_width=v->cw;p->core_height=v->ch;
    p->hud_generation = g_generation; p->phase = phase; p->valid = 1;p->zoom=level;p->zoom_pending=0;
    /* Menu tracking can change to an unsupported nested popup before another
       map redraw. Keep the full clean parent, never the painted root box. */
    (void)pamiga_canvas_snapshot(&p->menu_base,&p->canvas);
    pamiga_popup_draw(&p->popup, &p->canvas, p->art.background);
    p->popup_generation = p->popup.generation;
    return 1;
#else
    (void)p; (void)now; return 0;
#endif
}
int pamiga_play_owned(const HostEvent *e)
{
    return ((e->type==HOST_EV_KEYUP||e->type==HOST_EV_KEYDOWN)&&e->vk>=0x70&&e->vk<=0x79&&g_hot.keys[e->vk-0x70])||
           (e->type == HOST_EV_LBUTTONUP && g_press[0]) ||
           (e->type == HOST_EV_RBUTTONUP && g_press[1]) ||
           (e->type == HOST_EV_MOUSEMOVE && (g_press[0] || g_press[1]));
}
int pamiga_play_pointer_hidden(void){return g_fx.kind!=0||g_fx.shown;}
int pamiga_play_menu_context(const HostEvent *e,uint16_t *window,uint32_t *serial)
{
#if CIV_OBSERVER
    W16qMenu state;int b;
    if(!e||!window||!serial)return 0;
    if(e->type==HOST_EV_LBUTTONUP)b=0;
    else if(e->type==HOST_EV_RBUTTONUP)b=1;
    else if(e->type==HOST_EV_MOUSEMOVE)b=g_press[0]?0:g_press[1]?1:-1;
    else return 0;
    if(b>=0&&g_press[b]) {
        if(g_press[b]!=2||!g_menu_press[b]||!g_menu_serial[b])return 0;
        if(!w16q_menu_state(&state)||state.hwnd!=g_menu_window[b]||state.depth<1||
           g_menu_serial[b]!=g_menu_epoch||w16q_active()!=state.hwnd)return 0;
        *window=g_menu_window[b];*serial=g_menu_serial[b];return *window!=0;
    }
    if(!w16q_menu_state(&state)||state.hwnd!=pmap_view_current()->hwnd||state.depth<1||w16q_active()!=state.hwnd)return 0;
    *window=state.hwnd;*serial=g_menu_epoch;return *window!=0&&*serial!=0;
#else
    (void)e;(void)window;(void)serial;return 0;
#endif
}
int pamiga_play_menu_point(PamigaPlay *p,const HostEvent *e,HostEvent *out,int max)
{
#if CIV_OBSERVER
    W16qMenu state;
    if(!p||!e||!out||max<1||e->frame!=PI_FRAME_AMIGA||e->ch==PI_CH_CAPTURE_LOST||
       present_profile_visible()!=PRESENT_PROFILE_AMIGA||pamiga_view()!=PAMIGA_VIEW_PLAY||
       !w16q_menu_state(&state)||state.hwnd!=pmap_view_current()->hwnd||state.depth!=1||
       pamiga_popup_read(&p->popup,p->art.assets,state.hwnd)!=1)return 0;
    out[0]=*e;out[0].frame=0;
    (void)pamiga_popup_point(&p->popup,e->x,e->y,&out[0].x,&out[0].y);return 1;
#else
    (void)p;(void)e;(void)out;(void)max;return 0;
#endif
}
void pamiga_play_menu_finish(const HostEvent *e)
{
    int b;if(!e)return;
    if(e->type==HOST_EV_LBUTTONUP)b=0;else if(e->type==HOST_EV_RBUTTONUP)b=1;else return;
    g_press[b]=g_menu_press[b]=g_ring[b]=0;g_menu_window[b]=0;g_menu_serial[b]=0;
}
int pamiga_play_filter(PamigaPlay *p, const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    const PmapView *v = pmap_view_current();
    int b = e->type == HOST_EV_RBUTTONDOWN || e->type == HOST_EV_RBUTTONUP;
    int down = e->type == HOST_EV_LBUTTONDOWN || e->type == HOST_EV_RBUTTONDOWN;
    int up = e->type == HOST_EV_LBUTTONUP || e->type == HOST_EV_RBUTTONUP;
    W16qWnd w;
    int popup;
    if (max < 1) return 0;
    if(e->type==HOST_EV_KEYDOWN&&e->vk>=0x70&&e->vk<=0x79&&g_hot.keys[e->vk-0x70])return 0;
    if(e->type==HOST_EV_KEYUP&&e->vk>=0x70&&e->vk<=0x79&&g_hot.keys[e->vk-0x70]) {
        g_hot.keys[e->vk-0x70]=0;return 0;
    }
    popup = pamiga_popup_read(&p->popup, p->art.assets, v->hwnd);
    if (up && g_press[b]) {
        int delivered = g_press[b] == 2;
        g_press[b] = 0;
        if (g_menu_press[b]) {
            uint16_t press_window=g_menu_window[b];uint32_t press_serial=g_menu_serial[b];
            g_menu_press[b] = 0;
            g_menu_window[b]=0;g_menu_serial[b]=0;
            if (!delivered) return 0;
            out[0] = *e; out[0].frame = 0; out[0].x = out[0].y = -1;
            if (e->frame == PI_FRAME_AMIGA && e->ch != PI_CH_CAPTURE_LOST && popup > 0&&
                press_window==v->hwnd&&press_serial==g_menu_epoch)
                (void)pamiga_popup_point(&p->popup, e->x, e->y, &out[0].x, &out[0].y);
            return 1;
        }
        if (g_ring[b]) {
            int n;
            g_ring[b] = 0; n = pmap_filter_ring(e, out, max);
            if (n && (e->ch == PI_CH_CAPTURE_LOST || e->frame != PI_FRAME_AMIGA)) {
                out[0].x = -1; out[0].y = -1;
            }
            return n;
        }
        if (!delivered || !w16q_wnd(g_press_window[b], &w)) return 0;
        out[0] = *e; out[0].frame = 0; out[0].x = g_press_x[b]; out[0].y = g_press_y[b];
        if (e->ch == PI_CH_CAPTURE_LOST || e->frame != PI_FRAME_AMIGA) {
            out[0].x = -1; out[0].y = -1;
        }
        return 1;
    }
    if (e->type == HOST_EV_MOUSEMOVE && (g_press[0] || g_press[1])) {
        if (g_menu_press[0] && popup > 0 && e->frame == PI_FRAME_AMIGA&&
            g_menu_window[0]==v->hwnd&&g_menu_serial[0]==g_menu_epoch) {
            out[0] = *e; out[0].frame = 0;
            (void)pamiga_popup_point(&p->popup, e->x, e->y, &out[0].x, &out[0].y); return 1;
        }
        return 0;
    }
    if (!p->valid || !allowed(p, v)) return 0;
    /* Menu tracking continues after the opening button is released. Forward
       free hover through the same native-to-core rectangles used by clicks,
       so headings and rows follow the pointer at every canvas size. */
    if(e->type==HOST_EV_MOUSEMOVE&&popup>0&&e->frame==PI_FRAME_AMIGA) {
        out[0]=*e;out[0].frame=0;
        (void)pamiga_popup_point(&p->popup,e->x,e->y,&out[0].x,&out[0].y);
        return 1;
    }
    if(e->type==HOST_EV_KEYDOWN&&e->vk>=0x70&&e->vk<=0x79) {
        int index=e->vk-0x70,i,count,head=index<6?2:3;uint16_t menu;W16Rect bar,items[16];W16qMenu tracking;
        W16qMenuItem item;
        if(g_hot.keys[index])return 0;g_hot.keys[index]=1;
        if(g_hot.command||max<2)return 0;
        count=w16q_menu_bar(v->hwnd,&menu,&bar,items,16);
        for(i=0;i<count&&i<16;i++)if(w16q_menu_item(menu,i,&item)&&strcmp(item.text,pamiga_bar_name(head))==0)break;
        if(i>=count||i>=16)return 0;
        g_hot.command=index<6?401+index:501+index-6;g_hot.window=v->hwnd;g_hot.expires=pamiga_now_us()+5000000u;
        if(w16q_menu_state(&tracking)&&tracking.hwnd==v->hwnd&&tracking.depth==1&&
           pamiga_bar_selected(&tracking,&item)&&strcmp(item.text,pamiga_bar_name(head))==0)return 0;
        /* No pre-hover: it could switch an open root before the down, making
         * that down close it again. Modifier key state is left untouched. */
        memset(out,0,2u*sizeof *out);out[0].type=HOST_EV_LBUTTONDOWN;out[0].buttons=1;
        out[0].x=(int16_t)((items[i].l+items[i].r)/2);out[0].y=(int16_t)((items[i].t+items[i].b)/2);
        out[1]=out[0];out[1].type=HOST_EV_LBUTTONUP;out[1].buttons=0;return 2;
    }
    if (e->type == HOST_EV_KEYDOWN || e->type == HOST_EV_KEYUP || e->type == HOST_EV_CHAR || e->type == HOST_EV_QUIT) {
        out[0] = *e; out[0].frame = 0; return 1;
    }
    if (!down) return 0;
    g_press[b] = 1;
    if (popup > 0) {
        if (b) {
            /* Native right-button cancel becomes the core menu loop's
             * outside right press. Keep its release owned after withdrawal. */
            out[0]=*e;out[0].frame=0;out[0].x=out[0].y=-1;
            g_press[b]=2;g_menu_press[b]=1;g_menu_window[b]=v->hwnd;g_menu_serial[b]=g_menu_epoch;return 1;
        }
        out[0] = *e; out[0].frame = 0;
        (void)pamiga_popup_point(&p->popup, e->x, e->y, &out[0].x, &out[0].y);
        /* A pre-hover would switch a heading before the down, making the
           core treat that same down as a second click which closes it. */
        g_press[0] = 2; g_menu_press[0] = 1;g_menu_window[0]=v->hwnd;g_menu_serial[0]=g_menu_epoch;return 1;
    }
    if (e->x < 0 || e->x >= p->canvas.width || e->y < 0 || e->y >= p->canvas.height) return 0;
    if (e->y < 8 && b) return 0;
    if (e->y < 8 && !b) {
        uint16_t menu;
        W16Rect bar, items[16];
        int count = w16q_menu_bar(v->hwnd, &menu, &bar, items, 16), i;
        int index = pamiga_bar_hit(p->art.assets,e->x);if(index<0)return 0;
        for (i = 0; i < count && i < 16; i++) {
            W16qMenuItem item;
            if (w16q_menu_item(menu, i, &item) && strcmp(item.text, pamiga_bar_name(index)) == 0) {
                g_press_x[b] = (int16_t)((items[i].l+items[i].r)/2);
                g_press_y[b] = (int16_t)((items[i].t+items[i].b)/2); g_press_window[b] = v->hwnd;
                g_press[b] = 2; g_menu_press[b] = 1; break;
            }
        }
    } else if (e->x < 80 && e->y < 58 && !b) {
        HostEvent ring = *e;
        ring.x = (int16_t)wrap(p->minimap_left+e->x); ring.y = (int16_t)(p->minimap_top+e->y-8);
        if (ring.y < 0) ring.y = 0;
        if (ring.y > 49) ring.y = 49;
        g_ring[b] = 1; return pmap_filter_ring(&ring, out, max);
    } else if (e->x < 80 && !b && w16q_wnd((uint16_t)core_word(PA_g_statusWindowPort, NULL), &w)) {
        int gap = ((w.cr.b-w.cr.t)-240)/4, margin = ((w.cr.r-w.cr.l)-140)/2, i;
        W16Rect region;
        W16qRgn visible;
        if (e->y >= 72 && g_unit.unit != 128) return 0;
        if (gap < 0) gap = 0;
        if (gap > 10) gap = 10;
        if (!w.shown || !w.enabled || w16q_wnd_vis(w.hwnd, &visible) != 0) return 0;
        region.l = (int16_t)(w.cr.l+margin); region.r = (int16_t)(w.cr.r-margin-1);
        region.t = (int16_t)(w.cr.t+(e->y < 72 ? gap+1 : 3*gap+71));
        region.b = (int16_t)(e->y < 72 ? w.cr.t+gap+29 : w.cr.b-gap-1);
        for (i = 0; i < visible.n; i++) {
            W16Rect r = visible.r[i];
            if (r.l < region.l) r.l = region.l;
            if (r.r > region.r) r.r = region.r;
            if (r.t < region.t) r.t = region.t;
            if (r.b > region.b) r.b = region.b;
            if (r.l < r.r && r.t < r.b) {
                g_press_x[b] = (int16_t)((r.l+r.r)/2); g_press_y[b] = (int16_t)((r.t+r.b)/2);
                g_press_window[b] = w.hwnd; g_press[b] = 2; break;
            }
        }
    } else if (e->x >= 80 && w16q_wnd(v->hwnd, &w)) {
        int source_x=p->camera_x+(e->x-80)*zoom_q(p->zoom)/zoom_p(p->zoom);
        int source_y=p->camera_y+(e->y-8)*zoom_q(p->zoom)/zoom_p(p->zoom);
        int wx=wrap(source_x/16),wy=fdiv16(source_y);
        int px=wx*32+(source_x%16)*2-v->xv,py=wy*32+(source_y%16)*2-v->yv;
        W16qRgn visible;
        int i;
        if (px < 0) px += 2560;
        if (px >= v->cw || py < 0 || py >= v->ch) {
            HostEvent ring = *e; ring.x = (int16_t)wx; ring.y = (int16_t)wy;
            g_ring[b] = 1; return pmap_filter_ring(&ring, out, max);
        }
        if (w16q_wnd_vis(w.hwnd, &visible) != 0) return 0;
        px += w.cr.l; py += w.cr.t;
        for (i = 0; i < visible.n; i++) if (px >= visible.r[i].l && px < visible.r[i].r &&
            py >= visible.r[i].t && py < visible.r[i].b) {
            g_press_x[b] = (int16_t)px; g_press_y[b] = (int16_t)py; g_press_window[b] = w.hwnd; g_press[b] = 2; break;
        }
        if (g_press[b] != 2) {
            /* MODERN-49: the square lies in the core's view under one of the core's own windows (its World Map or
               status window over the filled map window): the World Map's click for it, as for a square outside */
            HostEvent ring = *e; ring.x = (int16_t)wx; ring.y = (int16_t)wy;
            g_ring[b] = 1; return pmap_filter_ring(&ring, out, max);
        }
    }
    if (g_press[b] != 2 || max < 2) { g_press[b] = 1; return 0; }
    if(g_menu_press[b]){g_menu_window[b]=v->hwnd;g_menu_serial[b]=0;}
    out[0] = *e; out[0].type = HOST_EV_MOUSEMOVE; out[0].frame = 0;
    out[0].x = g_press_x[b]; out[0].y = g_press_y[b]; out[0].buttons = (uint16_t)(e->buttons & ~(b ? 2u : 1u));
    out[1] = *e; out[1].frame = 0; out[1].x = g_press_x[b]; out[1].y = g_press_y[b]; return 2;
#else
    (void)p; (void)e; (void)out; (void)max; return 0;
#endif
}
int pamiga_play_release(PamigaPlay *p,HostEvent *out,int max)
{
#if CIV_OBSERVER
    W16qMenu state;W16qMenuItem item;int i,head;
    if(!g_hot.command)return 0;
    if(pamiga_now_us()>=g_hot.expires||!p->valid||present_profile_visible()!=PRESENT_PROFILE_AMIGA||
       pmap_view_current()->hwnd!=g_hot.window||!allowed(p,pmap_view_current())){g_hot.command=0;return 0;}
    if(max<3||!w16q_menu_state(&state))return 0;
    head=g_hot.command<500?2:3;
    if(state.hwnd!=g_hot.window||state.depth!=1||
       !pamiga_bar_selected(&state,&item)) {
        g_hot.command=0;return 0;
    }
    /* take_input asks release before our queued heading click is retrieved.
     * An earlier root can still be open here: await the requested heading's
     * actual readback, with the same window/profile/expiry bounds above. */
    if(strcmp(item.text,pamiga_bar_name(head))!=0)return 0;
    for(i=0;i<state.lv[1].n;i++)if(w16q_menu_item(state.lv[1].hmenu,i,&item)&&item.id==g_hot.command)break;
    g_hot.command=0;if(i==state.lv[1].n||!item.has_rect||(item.flags&3u))return 0;
    memset(out,0,3u*sizeof *out);out[0].type=HOST_EV_MOUSEMOVE;
    out[0].x=(int16_t)((item.rect.l+item.rect.r)/2);out[0].y=(int16_t)((item.rect.t+item.rect.b)/2);
    out[1]=out[0];out[1].type=HOST_EV_LBUTTONDOWN;out[1].buttons=1;
    out[2]=out[0];out[2].type=HOST_EV_LBUTTONUP;return 3;
#else
    (void)p;(void)out;(void)max;return 0;
#endif
}
/* NW-10 (docs/native-windows-record.md 16): the page's pens and font for the OS native panels' title strips; reads
 * the page's palette and art only (no drawing on the page, no state) */
int pamiga_play_pens(uint32_t rgb[4])
{
    static const int pen[4]={15,8,0,11};
    const PamigaPlay *p=pamiga_play();
    int i;
    if(!p||!p->canvas.pixels||!p->art.assets)return 0;
    for(i=0;i<4;i++){
        const uint8_t *c=p->canvas.rgb+3*pen[i];
        rgb[i]=((uint32_t)c[0]<<16)|((uint32_t)c[1]<<8)|(uint32_t)c[2];
    }
    return 1;
}
int pamiga_play_title(const char *text,uint32_t ink,uint32_t paper,uint32_t *dst,int32_t w,int32_t h,int32_t *tw)
{
    const PamigaPlay *p=pamiga_play();
    const AmigaFont *f;
    PamigaCanvas c;
    uint8_t rgb[768];
    uint32_t n=0,i;
    int top;
    if(!p||!p->art.assets||!text||!dst||!tw||w<1||h<1||w>1024||h>64)return 0;
    f=pamiga_assets_font(p->art.assets,1);
    if(!f||f->height<1)return 0;
    while(n<127&&text[n]!=0)n++;
    memset(&c,0,sizeof c);
    if(!pamiga_canvas_init(&c,(unsigned)w,(unsigned)h))return 0;
    memset(rgb,0,sizeof rgb);
    rgb[0]=(uint8_t)(paper>>16);rgb[1]=(uint8_t)(paper>>8);rgb[2]=(uint8_t)paper;
    rgb[3]=(uint8_t)(ink>>16);rgb[4]=(uint8_t)(ink>>8);rgb[5]=(uint8_t)ink;
    pamiga_canvas_palette(&c,rgb);
    pamiga_canvas_fill(&c,0,0,(int16_t)w,(int16_t)h,0);
    top=(h-(int)f->height)/2;
    pamiga_canvas_text(&c,f,0,(int16_t)top,(const uint8_t *)text,n,1,0,0);
    for(i=0;i<(uint32_t)w*(uint32_t)h;i++)dst[i]=c.pixels[i]==1?ink:paper;
    *tw=pamiga_text_width(f,(const uint8_t *)text,n);
    pamiga_canvas_free(&c);
    return 1;
}
