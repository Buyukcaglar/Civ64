/* Source-independent canvas ownership expectations; synthetic pixels only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TEST_ATARI
#include "patari_namespace.h"
#endif
#include "pamiga_draw.h"
static int checks,failures;
static uint8_t fixed_rgb[768];
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
void *host_alloc(size_t n){void *p=calloc(1,n?n:1);if(!p)exit(3);return p;}
void host_free(void *p){free(p);}
const uint8_t *patari_fixed_palette(void){return fixed_rgb;}
int amiga_font_glyph(const AmigaFont *f,unsigned code,AmigaGlyph *g){(void)f;(void)code;(void)g;return 0;}
int amiga_font_pixel(const AmigaFont *f,const AmigaGlyph *g,unsigned x,unsigned y){(void)f;(void)g;(void)x;(void)y;return 0;}
int main(void)
{
    PamigaCanvas parent,child,nested,snapshot;AmigaImage image;
    memset(&parent,0,sizeof parent);memset(&child,0,sizeof child);memset(&nested,0,sizeof nested);
    CHECK(pamiga_canvas_init(&parent,600,400)&&pamiga_canvas_init(&child,320,200)&&
          pamiga_canvas_init(&nested,320,200),"canvases initialize without startup policy");
    memset(&snapshot,0,sizeof snapshot);memset(&image,0,sizeof image);
    CHECK(!parent.startup_frame&&!child.startup_frame,"fresh canvas has no inherited scene");
    parent.startup_frame=1;
    CHECK(pamiga_canvas_capture(&child,&parent,PAMIGA_ANCHOR_CENTER)&&child.startup_frame,"centred modal capture retains startup policy");
    pamiga_canvas_fill(&child,56,16,209,40,2);
    CHECK(child.startup_frame,"partial note paint retains startup density");
    CHECK(pamiga_canvas_capture(&nested,&child,PAMIGA_ANCHOR_ROOT)&&nested.startup_frame,"nested re-anchored capture retains startup policy");
    CHECK(pamiga_canvas_snapshot(&snapshot,&nested)&&snapshot.startup_frame,"full shown-frame snapshot retains startup policy");
    pamiga_canvas_fill(&nested,0,0,320,200,0);
    CHECK(!nested.startup_frame&&snapshot.startup_frame,"independent replacement clears only its own policy");
    pamiga_canvas_copy(&nested,&child,0,0,320,200,0,0);
    CHECK(nested.startup_frame,"whole page copy preserves modal origin");
    image.width=320;image.height=200;image.pixels=host_alloc(64000);memset(image.pixels,1,64000);
    pamiga_canvas_image(&nested,&image,0,0,320,200,0,0,PAMIGA_BLIT_ZERO);
    CHECK(nested.startup_frame,"masked full-size image remains an overlay");
    pamiga_canvas_image(&nested,&image,0,0,320,200,0,0,PAMIGA_BLIT_OPAQUE);
    CHECK(!nested.startup_frame,"opaque full-page successor discards startup policy");
    CHECK(pamiga_canvas_capture(&nested,&child,PAMIGA_ANCHOR_CENTER)&&nested.startup_frame,"fresh nested capture restores parent policy");
    CHECK(!pamiga_canvas_capture(&nested,NULL,PAMIGA_ANCHOR_CENTER)&&!nested.startup_frame,"failed capture cannot keep stale startup policy");
    pamiga_canvas_free(&parent);pamiga_canvas_free(&child);
    CHECK(snapshot.startup_frame,"snapshot keeps policy after original owner is freed");
    CHECK(pamiga_canvas_resize(&snapshot,320,200)&&!snapshot.startup_frame,"resized replacement discards policy");
    pamiga_canvas_free(&nested);pamiga_canvas_free(&snapshot);host_free(image.pixels);
    printf("canvas_origin: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
