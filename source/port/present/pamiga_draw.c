#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "host.h"
#include "pamiga_draw.h"
#ifdef CIV_ATARI_ST
#include "pamiga_assets.h"
#endif
#ifdef CIV_ATARI_ST
#define NATIVE_PEN_MASK 15u
#else
#define NATIVE_PEN_MASK 31u
#endif

struct PamigaBackdrop {
    unsigned refs;
    int32_t w,h;
    uint32_t *pixels;
};
struct PamigaCaptureCache {
    /* This page is used only by whole copies, never as a capture source. */
    PamigaCanvas page;
};
static void backdrop(PamigaCanvas *c,PamigaBackdrop *b,int x,int y)
{
    if(c->backdrop==b&&c->origin_x==x&&c->origin_y==y)return;
    if(b)b->refs++;
    if(c->backdrop&&!--c->backdrop->refs){host_free(c->backdrop->pixels);host_free(c->backdrop);}
    c->backdrop=b;c->origin_x=(int16_t)x;c->origin_y=(int16_t)y;
    /* Moving an overlay within the same-sized parent must restore the old
       page pixels, but need not repeatedly allocate the complete output. */
    if(!b||c->composed.w!=b->w||c->composed.h!=b->h)present_frame_free(&c->composed);
    c->composed_invalid=b!=NULL;c->indexed_dirty=1;
}
static void dirty(PamigaCanvas *c, int x, int y, int w, int h)
{
    PresentRect r = {x, y, x + w, y + h};
    present_rect_clip(&r, c->width, c->height);
    present_rect_union(&c->dirty, &r);
    c->indexed_dirty=1;
}
int pamiga_canvas_init(PamigaCanvas *c, unsigned w, unsigned h)
{
    if (c == NULL) return 0;
    memset(c, 0, sizeof *c);
    if (w == 0u || h == 0u || w > 1472u || h > 864u) return 0;
    c->width = (uint16_t)w; c->height = (uint16_t)h;
    c->capacity=w*h;
    c->pixels = (uint8_t *)host_alloc((size_t)w * h);
    present_frame_init(&c->frame, (int32_t)w, (int32_t)h);
    dirty(c, 0, 0, (int)w, (int)h);
    return 1;
}
int pamiga_canvas_resize(PamigaCanvas *c,unsigned w,unsigned h)
{
    if(!c||!c->pixels||w<1||h<1||w>1472u||h>864u||w*h>c->capacity)return 0;
    if(c->width==w&&c->height==h)return 1;
    backdrop(c,NULL,0,0);c->startup_frame=c->map_frame=0;
    c->width=(uint16_t)w;c->height=(uint16_t)h;c->frame.w=(int32_t)w;c->frame.h=(int32_t)h;
    memset(c->pixels,0,(size_t)w*h);memset(&c->dirty,0,sizeof c->dirty);memset(&c->frame.damage,0,sizeof c->frame.damage);
    dirty(c,0,0,(int)w,(int)h);return 1;
}
void pamiga_canvas_free(PamigaCanvas *c)
{
    if (c == NULL) return;
    if(c->capture_cache){pamiga_canvas_free(&c->capture_cache->page);host_free(c->capture_cache);}
    backdrop(c,NULL,0,0);host_free(c->indexed_pixels);
    host_free(c->pixels);
    present_frame_free(&c->frame);
    memset(c, 0, sizeof *c);
}
void pamiga_canvas_palette(PamigaCanvas *c, const uint8_t rgb[768])
{
#ifdef CIV_ATARI_ST
    /* Native Atari LoadRGB4/cycle entrypoints are stubs. Setcolor installs
     * one palette at startup; scene requests still keep their original waits. */
    rgb = patari_fixed_palette();
#endif
    if (c == NULL || c->pixels == NULL || rgb == NULL || memcmp(c->rgb, rgb, sizeof c->rgb) == 0) return;
    memcpy(c->rgb, rgb, sizeof c->rgb);
    dirty(c, 0, 0, c->width, c->height);
}
void pamiga_canvas_fill(PamigaCanvas *c, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t colour)
{
    PresentRect r = {x, y, (int)x + w, (int)y + h};
    int row;
    if (c == NULL || c->pixels == NULL || w <= 0 || h <= 0) return;
    present_rect_clip(&r, c->width, c->height);
    if (present_rect_empty(&r)) return;
    if(r.l==0&&r.t==0&&r.r==c->width&&r.b==c->height){backdrop(c,NULL,0,0);c->startup_frame=c->map_frame=0;}
    for (row = r.t; row < r.b; row++) memset(c->pixels + (uint32_t)row * c->width + r.l, colour & NATIVE_PEN_MASK, (size_t)(r.r - r.l));
    present_rect_union(&c->dirty, &r);
    c->indexed_dirty=1;
}
void pamiga_canvas_recolour(PamigaCanvas *c, int16_t x, int16_t y, int16_t w, int16_t h,
                            uint8_t from, uint8_t to)
{
    PresentRect r = {x, y, (int)x + w, (int)y + h};
    int row, col;
    if (c == NULL || c->pixels == NULL || w <= 0 || h <= 0) return;
    present_rect_clip(&r, c->width, c->height);
    if (present_rect_empty(&r)) return;
#ifdef CIV_ATARI_ST
    from &= NATIVE_PEN_MASK;
#endif
    for (row = r.t; row < r.b; row++) {
        for (col = r.l; col < r.r; col++) {
            uint8_t *pixel = c->pixels + (uint32_t)row * c->width + (uint32_t)col;
            if (*pixel == from) *pixel = to & NATIVE_PEN_MASK;
        }
    }
    present_rect_union(&c->dirty, &r);
    c->indexed_dirty=1;
}
/* Clip both surfaces together, keeping source and destination correspondence. */
static int clip(int *sx, int *sy, int *w, int *h, int *dx, int *dy, int sw, int sh, int dw, int dh)
{
    int n;
    if (*sx < 0) { n = -*sx; *sx = 0; *dx += n; *w -= n; }
    if (*sy < 0) { n = -*sy; *sy = 0; *dy += n; *h -= n; }
    if (*dx < 0) { n = -*dx; *dx = 0; *sx += n; *w -= n; }
    if (*dy < 0) { n = -*dy; *dy = 0; *sy += n; *h -= n; }
    if (*w > sw - *sx) *w = sw - *sx;
    if (*w > dw - *dx) *w = dw - *dx;
    if (*h > sh - *sy) *h = sh - *sy;
    if (*h > dh - *dy) *h = dh - *dy;
    return *w > 0 && *h > 0;
}
void pamiga_canvas_image(PamigaCanvas *c, const AmigaImage *im,
                         int16_t source_x, int16_t source_y, int16_t width, int16_t height,
                         int16_t dest_x, int16_t dest_y, unsigned mask)
{
    int sx = source_x, sy = source_y, w = width, h = height, dx = dest_x, dy = dest_y, x, y;
    if (c == NULL || im == NULL || c->pixels == NULL || im->pixels == NULL ||
        !clip(&sx, &sy, &w, &h, &dx, &dy, im->width, im->height, c->width, c->height)) return;
    if(mask==PAMIGA_BLIT_OPAQUE&&dx==0&&dy==0&&w==c->width&&h==c->height){backdrop(c,NULL,0,0);c->startup_frame=c->map_frame=0;}
    for (y = 0; y < h; y++) {
        uint32_t from = (uint32_t)(sy + y) * im->width + (uint32_t)sx;
        uint32_t to = (uint32_t)(dy + y) * c->width + (uint32_t)dx;
        for (x = 0; x < w; x++) {
            uint8_t pixel = im->pixels[from + (uint32_t)x];
            if (((mask & PAMIGA_BLIT_MASK) == 0u || im->alpha == NULL || im->alpha[from + (uint32_t)x]) &&
                ((mask & PAMIGA_BLIT_ZERO) == 0u || pixel != 0u)) c->pixels[to + (uint32_t)x] = pixel;
        }
    }
    dirty(c, dx, dy, w, h);
}
void pamiga_canvas_copy(PamigaCanvas *dst, const PamigaCanvas *src,
                        int16_t source_x, int16_t source_y, int16_t width, int16_t height,
                        int16_t dest_x, int16_t dest_y)
{
    int sx = source_x, sy = source_y, w = width, h = height, dx = dest_x, dy = dest_y, y, reverse;
    /* Whole native-page copies from an expanded parent are snapshots, never
       an implicit top-left crop. Explicit subrect blits retain their geometry. */
    if(dst&&src&&dst!=src&&dst->width==320&&dst->height==200&&
       (src->width>320||src->height>200)&&sx==0&&sy==0&&dx==0&&dy==0&&w==320&&h==200){
        (void)pamiga_canvas_capture(dst,src,PAMIGA_ANCHOR_CENTER);return;
    }
    if (dst == NULL || src == NULL || dst->pixels == NULL || src->pixels == NULL ||
        !clip(&sx, &sy, &w, &h, &dx, &dy, src->width, src->height, dst->width, dst->height)) return;
    if(dst!=src&&sx==0&&sy==0&&dx==0&&dy==0&&w==dst->width&&h==dst->height&&
       dst->width==src->width&&dst->height==src->height)
        {backdrop(dst,src->backdrop,src->origin_x,src->origin_y);dst->startup_frame=src->startup_frame;dst->map_frame=src->map_frame;}
    reverse = dst == src && dy > sy && dy < sy + h;
    for (y = 0; y < h; y++) {
        int row = reverse ? h - y - 1 : y;
        memmove(dst->pixels + (uint32_t)(dy + row) * dst->width + (uint32_t)dx,
                src->pixels + (uint32_t)(sy + row) * src->width + (uint32_t)sx, (size_t)w);
    }
    dirty(dst, dx, dy, w, h);
}
static uint32_t rgb_colour(const uint8_t *rgb,unsigned i)
{return ((uint32_t)rgb[3*i]<<16)|((uint32_t)rgb[3*i+1]<<8)|rgb[3*i+2];}
static int palette_index(uint8_t rgb[768],unsigned *n,uint32_t colour)
{
    unsigned i;for(i=0;i<*n;i++)if(rgb_colour(rgb,i)==colour)return (int)i;
    if(*n==256)return -1;i=(*n)++;rgb[3*i]=(uint8_t)(colour>>16);
    rgb[3*i+1]=(uint8_t)(colour>>8);rgb[3*i+2]=(uint8_t)colour;return (int)i;
}
int pamiga_canvas_capture(PamigaCanvas *dst,const PamigaCanvas *src,int anchor)
{
    int w=src?(src->backdrop?src->backdrop->w:src->width):320;
    int h=src?(src->backdrop?src->backdrop->h:src->height):200;
    return pamiga_canvas_capture_at(dst,src,anchor==PAMIGA_ANCHOR_ROOT?0:(w-320)/2,
                                    anchor==PAMIGA_ANCHOR_ROOT?0:(h-200)/2);
}
int pamiga_canvas_capture_at(PamigaCanvas *dst,const PamigaCanvas *src,int ox,int oy)
{
    const PresentFrame *f;PamigaBackdrop *b=NULL;unsigned n=NATIVE_PEN_MASK+1u;
    PamigaCanvas *cached;PamigaCanvas *owner=(PamigaCanvas *)src;
    uint8_t rgb[768];int x,y;
    if(!dst||!dst->pixels||dst->width!=320||dst->height!=200||dst==src)return 0;
    if(ox<-32768||ox>32767||oy<-32768||oy>32767)return 0;
    if(!src||!src->pixels){pamiga_canvas_fill(dst,0,0,320,200,0);return 0;}
    if(src->width==320&&src->height==200&&
       ((!src->backdrop&&ox==0&&oy==0)||(src->backdrop&&src->origin_x==ox&&src->origin_y==oy))) {
        memcpy(dst->rgb,src->rgb,768);pamiga_canvas_copy(dst,src,0,0,320,200,0,0);return 1;
    }
    f=pamiga_canvas_peek((PamigaCanvas *)src);if(!f||f->w<320||f->h<200){pamiga_canvas_fill(dst,0,0,320,200,0);return 0;}
    cached=src->capture_cache?&src->capture_cache->page:NULL;
    /* Compare the actual composed parent, not a pointer or generation which
       could survive painting, a palette change or a nested overlay. The
       cached page is private and was saved before the caller could paint it. */
    if(cached&&cached->backdrop&&cached->origin_x==ox&&cached->origin_y==oy&&
       cached->backdrop->w==f->w&&cached->backdrop->h==f->h&&
       cached->startup_frame==src->startup_frame&&cached->map_frame==src->map_frame&&
       !memcmp(cached->rgb,src->rgb,3u*(NATIVE_PEN_MASK+1u))&&
       !memcmp(cached->backdrop->pixels,f->px,(size_t)f->w*f->h*sizeof *f->px)) {
        memcpy(dst->rgb,cached->rgb,768);pamiga_canvas_copy(dst,cached,0,0,320,200,0,0);return 1;
    }
    memcpy(rgb,src->rgb,768);
    /* Preflight before publishing any pixels or ownership. Native pens retain
       their indices; extra parent colours use otherwise unused palette slots. */
    for(y=0;y<200;y++)for(x=0;x<320;x++)if(x+ox>=0&&x+ox<f->w&&y+oy>=0&&y+oy<f->h&&
       palette_index(rgb,&n,f->px[(y+oy)*f->w+x+ox])<0){pamiga_canvas_fill(dst,0,0,320,200,0);return 0;}
    if(f->w>320||f->h>200||ox!=0||oy!=0){
        b=(PamigaBackdrop *)host_alloc(sizeof *b);b->refs=0;b->w=f->w;b->h=f->h;
        b->pixels=(uint32_t *)host_alloc((size_t)f->w*f->h*sizeof *b->pixels);
        memcpy(b->pixels,f->px,(size_t)f->w*f->h*sizeof *b->pixels);
    }
    backdrop(dst,b,ox,oy);dst->startup_frame=src->startup_frame;dst->map_frame=src->map_frame;memcpy(dst->rgb,rgb,768);
    for(y=0;y<200;y++)for(x=0;x<320;x++)dst->pixels[y*320+x]=(uint8_t)
        (x+ox>=0&&x+ox<f->w&&y+oy>=0&&y+oy<f->h?palette_index(rgb,&n,f->px[(y+oy)*f->w+x+ox]):0);
    dirty(dst,0,0,320,200);
    if(!owner->capture_cache){
        owner->capture_cache=(PamigaCaptureCache *)host_alloc(sizeof *owner->capture_cache);
        (void)pamiga_canvas_init(&owner->capture_cache->page,320,200);
    }
    cached=&owner->capture_cache->page;memcpy(cached->rgb,dst->rgb,768);
    pamiga_canvas_copy(cached,dst,0,0,320,200,0,0);return 1;
}
int pamiga_canvas_point(const PamigaCanvas *c,int16_t *x,int16_t *y)
{
    int px,py,on;
    if(!c||!x||!y)return 0;
    on=!c->backdrop||(*x>=0&&*y>=0&&*x<c->backdrop->w&&*y<c->backdrop->h);
    px=*x-c->origin_x;py=*y-c->origin_y;
    /* Keep out-of-page points outside even at signed16 coordinate extremes. */
    *x=(int16_t)(px<-32768?-32768:px>32767?32767:px);
    *y=(int16_t)(py<-32768?-32768:py>32767?32767:py);
    return on&&px>=0&&py>=0&&px<c->width&&py<c->height;
}
int pamiga_canvas_indexed(PamigaCanvas *c,const uint8_t **pixels,int32_t *w,int32_t *h,uint8_t rgb[768])
{
    const PresentFrame *f;uint32_t count,i;unsigned n=NATIVE_PEN_MASK+1u;
    if(!c||!pixels||!w||!h||!rgb||!c->pixels)return 0;
    if(!c->backdrop){*pixels=c->pixels;*w=c->width;*h=c->height;memcpy(rgb,c->rgb,768);return 1;}
    f=pamiga_canvas_peek(c);if(!f)return 0;count=(uint32_t)f->w*(uint32_t)f->h;
    if(c->indexed_capacity<count){host_free(c->indexed_pixels);c->indexed_pixels=(uint8_t *)host_alloc(count);c->indexed_capacity=count;c->indexed_dirty=1;}
    if(c->indexed_dirty){
        memcpy(c->indexed_rgb,c->rgb,768);c->indexed_ok=1;
        for(i=0;i<count;i++){int pen=palette_index(c->indexed_rgb,&n,f->px[i]);if(pen<0){c->indexed_ok=0;break;}c->indexed_pixels[i]=(uint8_t)pen;}
        c->indexed_dirty=0;
    }
    if(!c->indexed_ok)return 0;
    *pixels=c->indexed_pixels;*w=f->w;*h=f->h;memcpy(rgb,c->indexed_rgb,768);return 1;
}
int pamiga_canvas_snapshot(PamigaCanvas *dst,const PamigaCanvas *src)
{
    const uint8_t *pixels;uint8_t rgb[768];int32_t w,h;
    if(!dst||!src||dst==src||!pamiga_canvas_indexed((PamigaCanvas *)src,&pixels,&w,&h,rgb))return 0;
    if(!dst->pixels||dst->capacity<(uint32_t)w*(uint32_t)h){pamiga_canvas_free(dst);if(!pamiga_canvas_init(dst,(unsigned)w,(unsigned)h))return 0;}
    if(!pamiga_canvas_resize(dst,(unsigned)w,(unsigned)h))return 0;
    backdrop(dst,NULL,0,0);dst->startup_frame=src->startup_frame;dst->map_frame=src->map_frame;
    memcpy(dst->rgb,rgb,768);memcpy(dst->pixels,pixels,(size_t)w*h);dirty(dst,0,0,w,h);return 1;
}
int pamiga_text_width(const AmigaFont *font, const uint8_t *text, uint32_t length)
{
    uint32_t i;
    int width = 0;
    AmigaGlyph glyph;
    if (font == NULL || text == NULL || length > 4096u) return 0;
    for (i = 0u; i < length && text[i] != 0u; i++) {
        if ((text[i] & 0x80u) == 0u && amiga_font_glyph(font, text[i], &glyph)) width += glyph.advance;
    }
    return width;
}
void pamiga_canvas_text(PamigaCanvas *c, const AmigaFont *font,
                        int16_t left, int16_t top, const uint8_t *text, uint32_t length,
                        uint8_t foreground, uint8_t background, int jam2)
{
    uint32_t i;
    int x = left;
    if (c == NULL || c->pixels == NULL || font == NULL || text == NULL || length > 4096u) return;
    foreground &= NATIVE_PEN_MASK; background &= NATIVE_PEN_MASK;
    for (i = 0u; i < length && text[i] != 0u; i++) {
        AmigaGlyph glyph;
        unsigned gx, gy;
        int start = x;
        if ((text[i] & 0x80u) != 0u) { foreground = text[i] & NATIVE_PEN_MASK; continue; }
        if (!amiga_font_glyph(font, text[i], &glyph)) continue;
#ifdef CIV_ATARI_ST
        /* _Text 66c32 jumps past CharSpace for an empty CharLoc glyph.
         * _CharWidth still measures its space, matching the native mismatch. */
        if (glyph.width == 0u) continue;
#endif
        x += glyph.bearing;
        /* Supplied fonts have nonnegative CharSpace and zero CharKern. Bounds
           below also keep a caller's unusual but decoded metrics safe. */
        if (jam2 && x + glyph.advance > start && start >= -32768 && start <= 32767 &&
            x + glyph.advance - start <= 32767) {
            pamiga_canvas_fill(c, (int16_t)start, top, (int16_t)(x + glyph.advance - start),
                                (int16_t)font->height, background);
        }
        for (gy = 0u; gy < font->height; gy++) {
            int py = (int)top + (int)gy;
            if (py < 0 || py >= c->height) continue;
            for (gx = 0u; gx < glyph.width; gx++) {
                int px = x + (int)gx;
                if (px >= 0 && px < c->width && amiga_font_pixel(font, &glyph, gx, gy))
                    c->pixels[(uint32_t)py * c->width + (uint32_t)px] = foreground;
            }
        }
        dirty(c, x, top, glyph.width, font->height);
        x += glyph.advance;
    }
}
const PresentFrame *pamiga_canvas_peek(PamigaCanvas *c)
{
    PresentRect changed;int x,y;
    if (c == NULL || c->pixels == NULL) return NULL;
    changed=c->dirty;
    if(!present_rect_empty(&changed))c->indexed_dirty=1;
    if (!present_rect_empty(&c->dirty)) {
        present_frame_from_indexed(&c->frame, c->pixels, c->width, c->rgb, c->dirty);
        memset(&c->dirty, 0, sizeof c->dirty);
    }
    if(c->backdrop){
        PresentRect visible;
        if(!c->composed.px){
            present_frame_init(&c->composed,c->backdrop->w,c->backdrop->h);
            c->composed_invalid=1;
        }
        if(c->composed_invalid){
            memcpy(c->composed.px,c->backdrop->pixels,(size_t)c->backdrop->w*c->backdrop->h*sizeof *c->composed.px);
            changed=(PresentRect){0,0,c->width,c->height};
            present_frame_damage(&c->composed,(PresentRect){0,0,c->composed.w,c->composed.h});
            c->composed_invalid=0;
        }
        visible=changed;visible.l+=c->origin_x;visible.r+=c->origin_x;
        visible.t+=c->origin_y;visible.b+=c->origin_y;present_rect_clip(&visible,c->composed.w,c->composed.h);
        for(y=visible.t;y<visible.b;y++)for(x=visible.l;x<visible.r;x++)
            c->composed.px[y*c->composed.w+x]=c->frame.px[(y-c->origin_y)*c->width+x-c->origin_x];
        if(!present_rect_empty(&visible)){
            present_frame_damage(&c->composed,visible);
        }
        return &c->composed;
    }
    return &c->frame;
}
const PresentFrame *pamiga_canvas_frame(PamigaCanvas *c, PresentRect *damage)
{
    const PresentFrame *frame = pamiga_canvas_peek(c);
    if (damage != NULL) {
        if (frame != NULL) *damage = frame->damage;
        else memset(damage, 0, sizeof *damage);
    }
    if (frame != NULL) {memset(&c->frame.damage, 0, sizeof c->frame.damage);memset(&c->composed.damage,0,sizeof c->composed.damage);}
    return frame;
}
