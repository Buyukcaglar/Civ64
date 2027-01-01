#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "pamiga_intro.h"

#ifdef CIV_ATARI_ST
/* _Title3b9c4..3b9d8 builds the320x80 sprite from logo.lbm row54;
 * _ShowSprite2 still places it at screen row64. Amiga's source begins64. */
enum { TITLE_SOURCE_Y=54 };
#else
enum { TITLE_SOURCE_Y=64 };
#endif
enum { TITLE_DEST_Y=64,TITLE_HEIGHT=80 };

/* Reads from credits.txt occur at these loop positions; the second loop has
 * +320. 0x6522a..65312 and0x65514..6562e. EOF leaves the previous buffer, as the
 * original fscanf("%[^\n]\n") does. Clearing the buffer is a separate cue. */
static const unsigned credit_at[] = {10,70,120,170,190,210,230,250,270,290,310,
                                    330,350,384,404,450,470,490,510,530,550,570,590,610};
static const unsigned clear_at[] = {50,160,370,436,630};

void pamiga_intro_free(PamigaIntro *in)
{
    if (in == NULL) return;
    pamiga_canvas_free(&in->canvas);
    pamiga_canvas_free(&in->band);
    pamiga_canvas_free(&in->target);
    memset(in, 0, sizeof *in);
}
void pamiga_intro_reset(PamigaIntro *in)
{
    if (in == NULL || in->assets == NULL) return;
    in->position = -1; in->strips = 0; in->finished = in->dissolving = 0;
    in->credit = NULL; in->credit_length = 0u; in->next_credit = 0u;
#ifdef CIV_ATARI_ST
    in->credit_offset = 0u;
#endif
    pamiga_canvas_fill(&in->canvas, 0, 0, 320, 200, 0);
    pamiga_canvas_fill(&in->band, 0, 0, 320, 24, 0);
    pamiga_canvas_palette(&in->canvas, in->logo->rgb);
}
int pamiga_intro_init(PamigaIntro *in, const PamigaAssets *assets)
{
    if (in == NULL) return 0;
    memset(in, 0, sizeof *in);
    if (assets == NULL) return 0;
    in->assets = assets;
    in->birth[0] = pamiga_assets_image(assets, "birth0.pix");
    in->birth[1] = pamiga_assets_image(assets, "birth1.pix");
    in->logo = pamiga_assets_image(assets, "logo.pix");
    if (in->birth[0] == NULL || in->birth[1] == NULL || in->logo == NULL ||
        in->birth[0]->width != 320u || in->birth[1]->width != 320u ||
        in->birth[0]->height < 176u || in->birth[1]->height < 176u ||
        in->logo->width != 320u || in->logo->height < TITLE_SOURCE_Y+TITLE_HEIGHT ||
        pamiga_assets_font(assets, 5u) == NULL) { memset(in, 0, sizeof *in); return 0; }
    if (!pamiga_canvas_init(&in->canvas, 320u, 200u) || !pamiga_canvas_init(&in->band, 320u, 24u) ||
        !pamiga_canvas_init(&in->target,320u,200u)) {
        pamiga_intro_free(in); return 0;
    }
    pamiga_intro_reset(in);
    return 1;
}
static void cues(PamigaIntro *in, unsigned p)
{
    unsigned i;
    for (i = 0u; i < sizeof clear_at / sizeof clear_at[0]; i++) {
        if (p == clear_at[i]) { in->credit = NULL; in->credit_length = 0u; }
    }
    for (i = 0u; i < sizeof credit_at / sizeof credit_at[0]; i++) {
        if (p == credit_at[i]) {
            uint32_t length;
#ifdef CIV_ATARI_ST
            /* _GetCredit 3d0b6 uses a non-LF scanset then scanf whitespace.
             * The trailing whitespace-only record is consumed with the last
             * credit, so subsequent EOF reads retain ALKIS until clear630. */
            const uint8_t *file = pamiga_assets_text(in->assets, "credits.txt", &length);
            uint32_t begin = in->credit_offset, end = begin;
            if (file != NULL) {
                while (end < length && file[end] != '\n' && file[end] != 0u) end++;
                if (end > begin) {
                    uint32_t display_end = end;
                    if (file[display_end-1u] == '\r') display_end--;
                    in->credit = file + begin; in->credit_length = display_end - begin;
                    while (end < length && (file[end] == ' ' || file[end] == '\t' ||
                           file[end] == '\r' || file[end] == '\n' || file[end] == '\v' || file[end] == '\f')) end++;
                    in->credit_offset = end;
                }
            }
#else
            const uint8_t *text;
            if (pamiga_assets_line(in->assets, "credits.txt", in->next_credit, &text, &length)) {
                in->credit = text; in->credit_length = length;
            }
#endif
            in->next_credit++;
        }
    }
}
static void panorama(PamigaIntro *in, int p)
{
    int part;
    const AmigaFont *font = pamiga_assets_font(in->assets, 5u);
    pamiga_canvas_fill(&in->canvas, 0, 12, 320, 176, 0);
    pamiga_canvas_fill(&in->band, 0, 0, 320, 24, 0);
    for (part = 0; part < 2; part++) {
        int dx = 320 - p + part * 320;
        const AmigaImage *im = in->birth[part];
        pamiga_canvas_image(&in->canvas, im, 0, 0, 320, 64, (int16_t)dx, 12, PAMIGA_BLIT_OPAQUE);
        pamiga_canvas_image(&in->band, im, 0, 64, 320, 24, (int16_t)dx, 0, PAMIGA_BLIT_OPAQUE);
        pamiga_canvas_image(&in->canvas, im, 0, 88, 320, 88, (int16_t)dx, 100, PAMIGA_BLIT_OPAQUE);
    }
    if (in->credit_length != 0u) {
        int x = 160 - pamiga_text_width(font, in->credit, in->credit_length) / 2;
        /* Original scratch positions184,182,183 minus176. Clipping to24rows
           is essential: the lower text pass must not spill into the artwork. */
        pamiga_canvas_text(&in->band, font, (int16_t)x, 8, in->credit, in->credit_length, 8, 0, 0);
        pamiga_canvas_text(&in->band, font, (int16_t)x, 6, in->credit, in->credit_length, 14, 0, 0);
        pamiga_canvas_text(&in->band, font, (int16_t)x, 7, in->credit, in->credit_length, 12, 0, 0);
    }
    pamiga_canvas_copy(&in->canvas, &in->band, 0, 0, 320, 24, 0, 76);
}
void pamiga_intro_finish(PamigaIntro *in)
{
    if (in == NULL || in->assets == NULL || in->finished) return;
    pamiga_canvas_fill(&in->canvas, 0, 0, 320, 200, 0);
    pamiga_canvas_image(&in->canvas, in->logo, 0, TITLE_SOURCE_Y, 320, TITLE_HEIGHT, 0, TITLE_DEST_Y, PAMIGA_BLIT_ZERO);
    in->finished = 1; in->dissolving = 0;
}
void pamiga_intro_advance(PamigaIntro *in, uint64_t ticks)
{
    int p, strips;
    if (in == NULL || in->assets == NULL || in->finished) return;
    if (ticks >= PAMIGA_INTRO_END) {
        /* 659AC calls10CAA(bank1), then explicitly copies the completed page.
         * That CPU-paced loop has no WaitTOF. Keep its exact pixel sequence
         * on the separate nominal CPU-work clock (pamiga_fx), not one frame. */
        if(!in->dissolving) {
            int i;
            /* A hidden profile or a long host stall may jump straight over
             * the hold. Reconstruct its complete source page before reveal. */
            for(i=in->position+1;i<=639;i++)cues(in,(unsigned)i);
            in->position=639;panorama(in,639);
            pamiga_canvas_image(&in->canvas,in->logo,0,TITLE_SOURCE_Y,320,TITLE_HEIGHT,0,TITLE_DEST_Y,PAMIGA_BLIT_ZERO);
            in->strips=PAMIGA_INTRO_STRIPS;
            pamiga_canvas_fill(&in->target,0,0,320,200,0);
            pamiga_canvas_image(&in->target,in->logo,0,TITLE_SOURCE_Y,320,TITLE_HEIGHT,0,TITLE_DEST_Y,PAMIGA_BLIT_ZERO);
            pamiga_dissolve_begin(&in->dissolve,(uint64_t)PAMIGA_INTRO_END*20000u);
            in->dissolving=1;
        }
        if(pamiga_dissolve_advance(&in->dissolve,&in->canvas,&in->target,
            ticks>UINT64_MAX/20000u?UINT64_MAX:ticks*20000u))pamiga_intro_finish(in);
        return;
    }
    /* Drawing precedes each floor(position*21/4) deadline. This is the nominal
       no-stall schedule: position1 can be drawn in tick0; position2 in tick5.
       Native CPU stalls can skip even positions; no host-load-dependent skip
       is reproduced, so unseen credits are consumed in original cue order. */
    p = ticks < 3354u ? (int)((ticks * 4u + 3u) / 21u) + 1 : 639;
    if (p > 639) p = 639;
    if (p > in->position) {
        int i;
        for (i = in->position + 1; i <= p; i++) cues(in, (unsigned)i);
        in->position = p;
        panorama(in, p);
    }
    strips = ticks < PAMIGA_INTRO_REVEAL ? 0 : (int)(ticks - PAMIGA_INTRO_REVEAL) + 1;
    if (strips > PAMIGA_INTRO_STRIPS) strips = PAMIGA_INTRO_STRIPS;
    if (strips > in->strips) {
        int x = in->strips * 4;
        pamiga_canvas_image(&in->canvas, in->logo, (int16_t)x, TITLE_SOURCE_Y, (int16_t)((strips - in->strips) * 4),
                            TITLE_HEIGHT, (int16_t)x, TITLE_DEST_Y, PAMIGA_BLIT_ZERO);
        in->strips = strips;
    }
}
