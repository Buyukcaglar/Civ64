#include <stddef.h>
#include <string.h>
#include "observe.h"
#include "w16_obs.h"
#include "dos/pdos_charmap.h"
#include "pamiga_popup.h"
static const int g_bar_x[5]={8,64,128,192,240};
static const unsigned g_bar_text[5]={0x158,0x15e,0x166,0x170,0x178};
/* Core MENU128 calls the first menu File. The native artwork still says Game;
   input and popup ownership bind to the real core title, not the painted label. */
static const char *const g_bar_name[5]={"File","Orders","Advisors","World","Civilopedia"};
int pamiga_bar_origin(int item){return item>=0&&item<5?g_bar_x[item]:-1;}
const char *pamiga_bar_name(int item){return item>=0&&item<5?g_bar_name[item]:"";}
int pamiga_bar_selected(const struct W16qMenu *state,struct W16qMenuItem *item)
{
#if CIV_OBSERVER
    W16Rect bar,rect[32];uint16_t menu;int n,i;
    if(!state||!item||state->lv[0].sel<0)return 0;
    n=w16q_menu_bar(state->hwnd,&menu,&bar,rect,32);
    if(menu!=state->lv[0].hmenu)return 0;
    for(i=0;i<n&&i<32;i++)if(rect[i].l==state->lv[0].sel_rect.l&&rect[i].t==state->lv[0].sel_rect.t&&
       rect[i].r==state->lv[0].sel_rect.r&&rect[i].b==state->lv[0].sel_rect.b)return w16q_menu_item(menu,i,item);
    return 0;
#else
    (void)state;(void)item;return 0;
#endif
}
int pamiga_bar_width(const PamigaAssets *assets,int item)
{
    uint32_t n;const uint8_t *s;
    if(item<0||item>=5)return 0;
    s=pamiga_assets_string(assets,4,g_bar_text[item],&n);
    return pamiga_text_width(pamiga_assets_font(assets,1),s,n);
}
int pamiga_bar_hit(const PamigaAssets *assets,int x)
{
    int i;
    for(i=0;i<5;i++) {
        int right=g_bar_x[i]+pamiga_bar_width(assets,i)+3;
        if(x>=g_bar_x[i]-3&&x<=right)return i;
    }return -1;
}

int pamiga_popup_root(PamigaPopup *p,const PamigaAssets *assets,const struct W16qMenu *root)
{
#if CIV_OBSERVER
    W16qMenu state;
    PamigaPopup next;
    W16qMenuItem title;
    static const int x[5] = {16,72,112,144,182};
    uint8_t text[PAMIGA_MENU_TEXT];
    uint32_t length = 0, disabled = 0;
    int i, kind = -1, row = 0, selected = -1;
    memset(&next, 0, sizeof next);
    next.assets=assets;
    if(!root)return -1;state=*root;
    /* A tracked child must not change the native root's geometry. The map
       owner and nested-menu owner both build level one through this path. */
    if (state.depth < 1 || state.depth >= W16Q_MENU_LEVELS || state.lv[1].sys || state.lv[1].n > 22 ||
        !pamiga_bar_selected(&state,&title)) return -1;
    for (i = 0; i < 5; i++) if (strcmp(title.text, pamiga_bar_name(i)) == 0) kind = i;
    if (kind < 0) return -1;
    if(kind==2) {
        unsigned found=0;uint32_t n;const uint8_t *s;
        /* Bind the six native choices by semantic command ID, not Windows
         * spacing rows or an empty/disabled placeholder's flag encoding. */
        for(i=0;i<state.lv[1].n;i++) {
            W16qMenuItem item;int native_row;
            if(!w16q_menu_item(state.lv[1].hmenu,i,&item)||!item.has_rect)return -1;
            if(item.flags&0x800u)continue;
            if(item.id<401||item.id>406)return -1;native_row=item.id-401;
            if(found&(1u<<(unsigned)native_row))return -1;found|=1u<<(unsigned)native_row;
            next.positions[native_row]=i;if(item.flags&3u)disabled|=1u<<(unsigned)native_row;
            if(state.lv[1].sel==i)selected=native_row;
        }
        if(found!=63u)return -1;
        s=pamiga_assets_string(assets,36,0x20c,&n);if(!s||n>=sizeof text)return -1;memcpy(text,s,n);length=n;
        s=pamiga_assets_string(assets,36,0x268,&n);if(!s||n>=sizeof text-length)return -1;memcpy(text+length,s,n);length+=n;row=6;
    }
    for (i = 0; kind!=2&&i < state.lv[1].n; i++) {
        W16qMenuItem item;
        uint8_t folded[128];
        size_t n;
        if (!w16q_menu_item(state.lv[1].hmenu, i, &item) || !item.has_rect) return -1;
        if (item.flags & 0x800u) {
            /* Native57696 has six consecutive advisor rows. The Windows
             * separator after City Status must not become an empty item. */
            if(kind==2)continue;
            if (length+1u >= sizeof text) return -1;
            text[length++] = '\n'; continue;
        }
        n = pdos_fold((const uint8_t *)item.text, strlen(item.text), folded, sizeof folded);
        if (length+2u+n >= sizeof text || row >= 32) return -1;
        text[length++] = ' '; memcpy(text+length, folded, n); length += (uint32_t)n; text[length++] = '\n';
        next.positions[row] = i;
        if (item.flags & 3u) disabled |= 1u << (unsigned)row;
        if (state.lv[1].sel == i) selected = row;
        row++;
    }
    if (!pamiga_menu_build(&next.menu, pamiga_assets_font(assets, 1), text, length, (int16_t)x[kind], 8)) return -1;
    if (next.menu.lines != (kind==2?row:state.lv[1].n) || next.menu.width+3 > 320) return -1;
    if (next.menu.x+next.menu.width+3 > 320) next.menu.x = (int16_t)(317-next.menu.width);
    next.menu.disabled = disabled;
    for (i = 0; i < next.menu.lines; i++) if (next.menu.line[i].item >= 0) {
        W16qMenuItem item;
        int item_row = next.menu.line[i].item;
        if (w16q_menu_item(state.lv[1].hmenu, next.positions[item_row], &item) && (item.flags & 8u))
            next.menu.text[next.menu.line[i].offset] = '^';
    }
    next.active = 1; next.selection = selected; next.handle = state.lv[1].hmenu; next.window = state.hwnd;
    next.generation = p->generation;
    if (memcmp(&next, p, sizeof next) != 0) { next.generation++; *p = next; }
    return 1;
#else
    (void)p; (void)assets; (void)root; return -1;
#endif
}
int pamiga_popup_read(PamigaPopup *p,const PamigaAssets *assets,uint16_t map_window)
{
#if CIV_OBSERVER
    W16qMenu state;
    if(!w16q_menu_state(&state)) {
        if(p->active){p->active=0;p->generation++;}
        return 0;
    }
    if(state.hwnd!=map_window||state.depth!=1)return -1;
    return pamiga_popup_root(p,assets,&state);
#else
    (void)p;(void)assets;(void)map_window;return -1;
#endif
}
void pamiga_popup_draw(const PamigaPopup *p, PamigaCanvas *c, const AmigaImage *texture)
{
    int x, y;
    PamigaMenu inner;
    if (!p->active) return;
    /* 5b000=1 in gameplay: texture the inside of the original frame, then
       draw rows without replacing that background. */
    for (y = 0; y < p->menu.height; y += 16) for (x = 0; x < p->menu.width; x += 32)
        pamiga_canvas_image(c, texture, 288, 120,
            (int16_t)(p->menu.width-x < 32 ? p->menu.width-x : 32),
            (int16_t)(p->menu.height-y < 16 ? p->menu.height-y : 16),
            (int16_t)(p->menu.x+1+x), (int16_t)(p->menu.y+1+y), PAMIGA_BLIT_OPAQUE);
    inner = p->menu;
    /* Use the shared native row routine's textured flag; geometry stays even. */
    inner.textured = 1;
    pamiga_menu_draw(c, &inner, p->selection);
}
int pamiga_popup_neutral(const struct W16qMenu *state,int level,int16_t *cx,int16_t *cy)
{
#if CIV_OBSERVER
    W16Rect r;int edge,k,x,y,i;
    if(!state||level<1||level>state->depth)return 0;r=state->lv[level].frame;
    for(edge=0;edge<4;edge++)for(k=0;k<(edge<2?r.r-r.l:r.b-r.t);k++) {
        x=edge<2?r.l+k:edge==2?r.l:r.r-1;
        y=edge<2?(edge==0?r.t:r.b-1):r.t+k;
        for(i=level+1;i<=state->depth;i++) {
            const W16Rect *d=&state->lv[i].frame;
            if(x>=d->l&&x<d->r&&y>=d->t&&y<d->b)break;
        }
        if(i>state->depth){*cx=(int16_t)x;*cy=(int16_t)y;return 1;}
    }
#else
    (void)state;(void)level;(void)cx;(void)cy;
#endif
    return 0;
}
int pamiga_popup_point(const PamigaPopup *p, int x, int y, int16_t *cx, int16_t *cy)
{
#if CIV_OBSERVER
    W16qMenu state;
    W16qMenuItem item;
    int row;
    *cx = *cy = -1;
    if (!p->active || !w16q_menu_state(&state) || state.hwnd != p->window ||
        state.depth != 1 || state.lv[1].hmenu != p->handle) return 0;
    row = pamiga_menu_hit(&p->menu, x, y);
    if (row >= 0 && row < p->menu.items && w16q_menu_item(p->handle, p->positions[row], &item) && item.has_rect) {
        *cx = (int16_t)((item.rect.l+item.rect.r)/2); *cy = (int16_t)((item.rect.t+item.rect.b)/2);
    } else if (x >= p->menu.x && x <= p->menu.x+p->menu.width && y >= p->menu.y+4) {
        int line = (y-p->menu.y-4)/p->menu.row_height;
        if (line < p->menu.lines && p->menu.line[line].item < 0 &&
            w16q_menu_item(p->handle, line, &item) && item.has_rect) {
            *cx = (int16_t)((item.rect.l+item.rect.r)/2); *cy = (int16_t)((item.rect.t+item.rect.b)/2);
        }
    } else if (y >= 0 && y < 8 && x >= 0 && x < 320) {
        int i, index = pamiga_bar_hit(p->assets,x);
        for (i = 0; i < state.lv[0].n; i++) if (w16q_menu_item(state.lv[0].hmenu, i, &item) &&
            index>=0&&item.has_rect && strcmp(item.text, pamiga_bar_name(index)) == 0) {
            *cx = (int16_t)((item.rect.l+item.rect.r)/2); *cy = (int16_t)((item.rect.t+item.rect.b)/2); break;
        }
    }
    if(*cx<0&&x>=p->menu.x&&x<=p->menu.x+p->menu.width+2&&
       y>=p->menu.y&&y<=p->menu.y+p->menu.height+2)
        (void)pamiga_popup_neutral(&state,1,cx,cy);
    return 1;
#else
    (void)p; (void)x; (void)y; (void)cx; (void)cy; return 0;
#endif
}
