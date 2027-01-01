#include <stddef.h>
#include <string.h>
#include "pamiga_birth.h"
#include "w16_obs.h"
#include "present.h"
#include "dosx/pdosx_bsync.h"            /* MODERN-52: the DOS Birth of the instance shown */

int pamiga_birth_init(PamigaBirth *b, const PamigaAssets *assets)
{
    unsigned i, record, picture = 0, narrative = 0;
    uint32_t length;
    const uint8_t *line;
    char name[] = "birth1.pix";
    if (b == NULL || assets == NULL) return 0;
    memset(b, 0, sizeof *b);
    if (pamiga_assets_font(assets, 7) == NULL) return 0;
    for (i = 1; i <= 8; i++) {
        name[5] = (char)('0' + i); memcpy(name + 8, "ix", 3);
        b->picture[i] = pamiga_assets_image(assets, name);
        memcpy(name + 8, "al", 3);
        b->palette[i] = pamiga_assets_image(assets, name);
        if (b->picture[i] == NULL || b->palette[i] == NULL ||
            b->picture[i]->width < 319 || b->picture[i]->height < 199) return 0;
    }
    for (record = 0; record < 64; record++) {
        if (!pamiga_assets_line(assets, "story.txt", record, &line, &length)) break;
        if (length < 4) {
            if (++picture > 8) return 0;
        } else {
            if (picture == 0 || ++narrative > 44) return 0;
            b->line[narrative] = line; b->length[narrative] = length;
            b->line_picture[narrative] = picture;
        }
    }
    if (record == 64 || picture != 8 || narrative != 44) return 0;
    if (!pamiga_canvas_init(&b->canvas, 320, 200)) return 0;
    b->assets = assets;
    pamiga_birth_reset(b);
    return 1;
}
void pamiga_birth_free(PamigaBirth *b)
{
    if (b == NULL) return;
    pamiga_canvas_free(&b->canvas); memset(b, 0, sizeof *b);
}
void pamiga_birth_reset(PamigaBirth *b)
{
    uint8_t black[768] = {0};
    if (b == NULL) return;
    memset(&b->warp, 0, sizeof b->warp);
    b->movie = 0; b->active = b->valid = b->held = b->drawn = 0;
    b->finished = 1; b->warp_frame = b->rendered_frame = -1;
    pamiga_canvas_palette(&b->canvas, black);
    pamiga_canvas_fill(&b->canvas, 0, 0, 320, 200, 0);
}

#if CIV_OBSERVER
static uint32_t fp(uint32_t p, unsigned offset)
{
    return (p & 0xffff0000u) | ((p + offset) & 0xffffu);
}
static int16_t word(const uint8_t *p)
{
    return (int16_t)((unsigned)p[0] | (unsigned)p[1] << 8);
}
static int32_t longword(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 |
                     (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}
static int script(PamigaBirth *b, const ObsProbe *p)
{
    uint8_t raw[PBS_ITEMS_MAX * 30];
    PbsItem items[PBS_ITEMS_MAX];
    uint32_t address, bytes, seek;
    int i, n, ok, count_ok, k;
    const char *why;
    b->movie = w16q_argptr(p, 0);
    if ((b->movie & 0xffffu) > 0xffe6u) return 0;
    address = w16q_rd32(fp(b->movie, 0x10), &ok);
    n = (int16_t)w16q_rd16(fp(b->movie, 0x14), &count_ok);
    if (!ok || !count_ok || n <= 0 || n > PBS_ITEMS_MAX) return 0;
    bytes = (uint32_t)n * 30u;
    if ((address & 0xffffu) + bytes > 0x10000u || w16q_read(address, raw, bytes) != bytes) return 0;
    memset(items, 0, sizeof items);
    for (i = 0; i < n; i++) {
        const uint8_t *r = raw + i * 30;
        PbsItem *it = &items[i];
        it->type = word(r); it->l = word(r + 2); it->t = word(r + 4);
        it->r = word(r + 6); it->b = word(r + 8);
        it->start = longword(r + 10); it->end = longword(r + 14);
        it->p1 = word(r + 18); it->p2 = word(r + 20);
        it->p3 = word(r + 22); it->p4 = word(r + 24);
        /* Bound arithmetic before invoking the shared validated table builder. */
        if (it->start < 0 || it->end < it->start || it->end > 1000000) return 0;
        if ((it->type == 3 || it->type == 4) &&
            (it->p1 <= 0 || (it->end - it->start) / it->p1 > 32767)) return 0;
    }
    if (pbs_warp_table(items, n, &b->warp, &why) != 0) return 0;
    for (i = 1; i <= 44; i++) {
        for (k = 1; k < 8 && b->warp.sw[k + 1] <= b->warp.ts[i]; k++) {}
        if ((unsigned)k != b->line_picture[i] || b->warp.ts[i] < b->warp.sw[1]) return 0;
    }
    seek = w16q_arg32(p, 2);
    if (seek > (uint32_t)b->warp.end) return 0;
    b->warp_frame = (int32_t)seek - 1;
    return 1;
}
#endif

void pamiga_birth_probe(PamigaBirth *b, const ObsProbe *p)
{
#if CIV_OBSERVER
    if (b == NULL || b->assets == NULL || p == NULL || p->phase != OBS_ENTER) return;
    if (p->id == OBS_P_SeekSequence && p->ra == 0x11e001aau) {
        pamiga_birth_reset(b);
        b->active = 1; b->valid = script(b, p); b->finished = !b->valid;
    } else if (b->active && p->id == OBS_P_SetGameCursor && p->ra == 0x11e0094eu) {
        b->held = 1;
    } else if (p->id == OBS_P_DestroySequencePlayer && p->ra == 0x11e001e8u) {
        b->active = b->valid = 0; b->movie = 0; b->finished = 1;
    }
#else
    (void)b; (void)p;
#endif
}

#if CIV_OBSERVER
static void render(PamigaBirth *b, int32_t frame)
{
    uint8_t rgb[768] = {0};
    unsigned picture = 0, narrative = 0, i, level = 1, steps = 1, step;
    const PbsWarpFade *fade;
    const AmigaFont *font;
    int width;
    for (i = 1; i <= 8; i++) if (frame >= b->warp.sw[i]) picture = i;
    for (i = 1; i <= 44; i++)
        if (frame >= b->warp.ts[i] && frame < b->warp.te[i]) narrative = i;
    pamiga_canvas_fill(&b->canvas, 0, 0, 320, 200, 0);
    if (picture != 0) {
        fade = &b->warp.in[picture];
        if (frame < fade->end) {
            steps = (unsigned)fade->steps;
            level = (unsigned)((frame - fade->start) / fade->tps);
        } else if (frame >= b->warp.out[picture].start) {
            fade = &b->warp.out[picture]; steps = (unsigned)fade->steps;
            step = (unsigned)((frame - fade->start) / fade->tps);
            level = step >= steps ? 0u : steps - step;
        }
        if (level > steps) level = steps;
        /* Retain RGB4 colours, with the Windows fade's discrete level. */
        for (i = 0; i < 96; i++)
            rgb[i] = (uint8_t)(17u * ((unsigned)b->palette[picture]->rgb[i] / 17u * level / steps));
        pamiga_canvas_image(&b->canvas, b->picture[picture], 0, 0, 319, 199, 0, 0, PAMIGA_BLIT_OPAQUE);
        if (narrative != 0) {
            font = pamiga_assets_font(b->assets, 7);
            width = pamiga_text_width(font, b->line[narrative], b->length[narrative]);
            pamiga_canvas_text(&b->canvas, font, (int16_t)(160 - width / 2), 160,
                               b->line[narrative], b->length[narrative], 11, 0, 0);
        }
    }
    pamiga_canvas_palette(&b->canvas, rgb);
    b->rendered_frame = frame; b->drawn = 1;
}
#endif
int pamiga_birth_advance(PamigaBirth *b, uint64_t ticks, int world_done)
{
    (void)ticks; (void)world_done;
#if CIV_OBSERVER
    int32_t frame;
    int ok;
    if (b == NULL || !b->active || !b->valid) return 0;
    if (b->held) return b->drawn;
    if (present_birth_sync_active()) {
        PdosBsync mark;
        (void)pdos_bsync(&mark);
        b->warp_frame = pbs_warp_frame(&b->warp, &mark, b->warp_frame);
        frame = b->warp_frame;
    } else {
        /* AdvanceMovie increments Movie.frame before dispatching that frame's
         * items. This is its last dispatched semantic frame, including at an
         * intermediate palette present (not a complete item-level replica). */
        frame = (int32_t)w16q_rd32(fp(b->movie, 0x16), &ok);
        if (!ok || frame < 0) { b->valid = 0; b->finished = 1; return 0; }
        frame--;
    }
    b->finished = frame >= b->warp.end;
    if (!b->drawn || frame != b->rendered_frame) render(b, frame);
    return 1;
#else
    (void)b;
    return 0;
#endif
}
