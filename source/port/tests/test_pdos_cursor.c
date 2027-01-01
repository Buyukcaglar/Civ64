/*
 * test_pdos_cursor.c - the DOS pointer of extension D4a (present/dos/pdos_cursor.c; design
 * docs/verify/ext-d1-draft-B.md 6.7, OPEN P21; DOS-PROFILE.md 2.5): the id table (the torch for
 * 129, 130, 134 and any other id; the GO arrow for 133; hidden for 131 and 132; the game's own
 * cursor, NULL, for 136..143), area C's hidden rule over every row, alpha 0 / 255, the shape's own
 * pixels (1x) on the N and on the A frame (extension UX1: the back end sets the displayed size)
 * through the palette of the frame presented, and `gen` (unchanged by anything that does not change
 * the pointer, changed by a DAC entry the shape uses or by the frame kind).
 *
 * The shapes are the real ones, read at run time from build\dosdata through the asset store (no DOS
 * byte is held by the test).  Usage: test_pdos_cursor <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_cursor.h"
#include "../present/dos/pdos_obs44.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_shapes.h"
#include "../present/observe.h"
#include "../present/present.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define TORCH 7
#define GOARROW 2

static void set_distinct(PdosDac *d, int salt)
{
    int i;
    for (i = 0; i < 256; i++) {
        d->v[i][0] = (uint8_t)((i * 3 + salt) & 63);
        d->v[i][1] = (uint8_t)((i * 5 + salt * 2 + 1) & 63);
        d->v[i][2] = (uint8_t)((i * 7 + salt * 3 + 2) & 63);
    }
    d->gen++;
}

/* the expected image: the shape's pixels at scale k through the DAC */
static int image_matches(const PdosCursorImg *c, const PdosShape *sh, const PdosDac *dac, int k)
{
    int x;
    int y;
    int bad = 0;
    if (c->w != sh->w * k || c->h != sh->h * k || c->argb == NULL) {
        return 0;
    }
    for (y = 0; y < c->h; y++) {
        for (x = 0; x < c->w; x++) {
            uint8_t idx = sh->px[(y / k) * sh->w + (x / k)];
            uint32_t want = 0u;
            if (idx != 0u) {
                want = 0xFF000000u | ((uint32_t)pdos_v8[dac->v[idx][0]] << 16) | ((uint32_t)pdos_v8[dac->v[idx][1]] << 8) |
                       pdos_v8[dac->v[idx][2]];
            }
            bad += c->argb[y * c->w + x] != want;
        }
    }
    return bad == 0;
}

static void fresh(void)
{
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_cursor_reset();
}

static void go_a_frame(void)
{
    pdos_compose_core_present((PresentRect){0, 0, 640, 480});
}

static void test_closed_store(void)
{
    const PdosCursorImg *c;
    fresh();
    CHECK(pdos_cursor_current() == NULL, "reset: no pointer of ours yet");
    pdos_cursor_set_id(129);
    pdos_cursor_update();
    c = pdos_cursor_current();
    CHECK(c != NULL && c->hidden == 1 && c->argb == NULL, "no DOS store: the shape is missing, the pointer is hidden");
}

static void test_ids(void)
{
    static const int torch_ids[] = {0, 1, 128, 129, 130, 134, 135, 144, 200, 999};
    static const int hidden_ids[] = {131, 132};
    const PdosCursorImg *c;
    const PdosShape *torch = pdos_shape(PDOS_SH_ICON, TORCH);
    const PdosShape *go = pdos_shape(PDOS_SH_ICON, GOARROW);
    size_t i;
    int id;
    fresh();
    set_distinct(&pdos_mn()->dac, 1);
    CHECK(torch != NULL && torch->px != NULL && go != NULL && go->px != NULL, "the torch (ICON 7) and the GO arrow (ICON 2) exist");
    if (torch == NULL || go == NULL) {
        return;
    }
    for (i = 0; i < sizeof torch_ids / sizeof torch_ids[0]; i++) {
        pdos_cursor_set_id(torch_ids[i]);
        pdos_cursor_update();
        c = pdos_cursor_current();
        CHECK(c != NULL && !c->hidden && image_matches(c, torch, &pdos_mn()->dac, 1) && c->hx == PDOS_POINTER_HOT_X &&
                  c->hy == PDOS_POINTER_HOT_Y,
              "id %d: the torch", torch_ids[i]);
    }
    pdos_cursor_set_id(133);
    pdos_cursor_update();
    c = pdos_cursor_current();
    CHECK(c != NULL && !c->hidden && image_matches(c, go, &pdos_mn()->dac, 1), "id 133 (GoTo): the GO arrow");
    for (i = 0; i < sizeof hidden_ids / sizeof hidden_ids[0]; i++) {
        pdos_cursor_set_id(hidden_ids[i]);
        pdos_cursor_update();
        c = pdos_cursor_current();
        CHECK(c != NULL && c->hidden == 1 && c->argb == NULL && c->w == 0 && c->h == 0, "id %d: hidden (movie, busy)", hidden_ids[i]);
    }
    for (id = 136; id <= 143; id++) {
        pdos_cursor_set_id(id);
        pdos_cursor_update();
        CHECK(pdos_cursor_current() == NULL, "id %d: the game's own cursor (NULL)", id);
    }
    pdos_cursor_set_id(129);
    pdos_cursor_update();
    CHECK(pdos_cursor_current() != NULL && !pdos_cursor_current()->hidden, "and back to the torch");
    /* C's hidden rule overrides every row */
    pdos_cursor_set_hidden_rule(1);
    for (id = 127; id <= 145; id++) {
        pdos_cursor_set_id(id);
        pdos_cursor_update();
        c = pdos_cursor_current();
        CHECK(c != NULL && c->hidden == 1 && c->argb == NULL, "hidden rule, id %d: hidden", id);
    }
    pdos_cursor_set_hidden_rule(0);
    pdos_cursor_set_id(136);
    pdos_cursor_update();
    CHECK(pdos_cursor_current() == NULL, "the rule off: 136 is the game's cursor again");
}

static void test_scale_and_palette(void)
{
    const PdosCursorImg *c;
    const PdosShape *torch = pdos_shape(PDOS_SH_ICON, TORCH);
    fresh();
    if (torch == NULL) {
        CHECK(0, "no torch");
        return;
    }
    set_distinct(&pdos_mn()->dac, 1);
    set_distinct(&pdos_ma()->dac, 9);
    pdos_cursor_set_id(129);
    pdos_cursor_update();
    c = pdos_cursor_current();
    CHECK(pdos_compose_kind() == PDOS_FRAME_N && c != NULL && image_matches(c, torch, &pdos_mn()->dac, 1),
          "the N frame: 1x, the N machine's DAC");
    go_a_frame();
    CHECK(pdos_compose_kind() == PDOS_FRAME_A, "a core present: the A frame");
    pdos_cursor_update();
    c = pdos_cursor_current();
    CHECK(c != NULL && image_matches(c, torch, &pdos_ma()->dac, 1) && c->hx == PDOS_POINTER_HOT_X &&
              c->hy == PDOS_POINTER_HOT_Y,
          "the A frame: 1x (UX1; it was 2x), the play palette");
    CHECK(c->w == torch->w && c->h == torch->h, "the shape's own size on the A frame too (%dx%d)", c->w, c->h);
    {   /* alpha 0 where the DOS pixel is 0, 255 elsewhere */
        int x;
        int y;
        int zero = 0;
        int full = 0;
        int other = 0;
        for (y = 0; y < c->h; y++) {
            for (x = 0; x < c->w; x++) {
                uint32_t a = c->argb[y * c->w + x] >> 24;
                zero += a == 0u;
                full += a == 255u;
                other += a != 0u && a != 255u;
            }
        }
        CHECK(other == 0 && zero > 0 && full > 0, "alpha is 0 or 255 only (%d transparent, %d opaque)", zero, full);
    }
}

static void test_gen(void)
{
    const PdosCursorImg *c;
    const PdosShape *torch = pdos_shape(PDOS_SH_ICON, TORCH);
    uint32_t g0;
    uint8_t used[256];
    int unused = -1;
    int usedi = -1;
    int i;
    size_t n;
    fresh();
    if (torch == NULL) {
        CHECK(0, "no torch");
        return;
    }
    memset(used, 0, sizeof used);
    for (n = 0u; n < (size_t)torch->w * torch->h; n++) {
        used[torch->px[n]] = 1u;
    }
    for (i = 255; i >= 1; i--) {
        if (!used[i]) {
            unused = i;
        }
    }
    for (i = 1; i < 256; i++) {
        if (used[i]) {
            usedi = i;
            break;
        }
    }
    CHECK(unused > 0 && usedi > 0, "the torch uses some entries (first %d) and not others (%d)", usedi, unused);
    set_distinct(&pdos_mn()->dac, 1);
    pdos_cursor_set_id(129);
    pdos_cursor_update();
    c = pdos_cursor_current();
    g0 = c->gen;
    pdos_cursor_update();
    pdos_cursor_update();
    CHECK(pdos_cursor_current()->gen == g0, "updates with nothing changed: gen is the same");
    /* layout changes that keep the frame kind do not change the pointer */
    {
        ObsProbe p = pdos_mkprobe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, 0x11E01234u, 10u);
        pdos_scene_on_probe(&p);
        pdos_scene_set_ready(1, 1);
        pdos_compose_set_wover(0);
        pdos_cursor_update();
        CHECK(pdos_cursor_current()->gen == g0, "a scene push that keeps the N frame: gen unchanged");
    }
    pdos_dac_set(&pdos_mn()->dac, unused, 1, 2, 3);
    pdos_cursor_update();
    CHECK(pdos_cursor_current()->gen == g0, "a DAC entry the shape does not use: gen unchanged");
    pdos_dac_set(&pdos_mn()->dac, usedi, 1, 2, 3);
    pdos_cursor_update();
    CHECK(pdos_cursor_current()->gen != g0, "a DAC entry the shape uses: gen changed");
    g0 = pdos_cursor_current()->gen;
    pdos_cursor_set_id(130);
    pdos_cursor_update();
    CHECK(pdos_cursor_current()->gen == g0, "another id with the same torch: gen unchanged");
    pdos_cursor_set_id(133);
    pdos_cursor_update();
    CHECK(pdos_cursor_current()->gen != g0, "the GO arrow: gen changed");
    g0 = pdos_cursor_current()->gen;
    pdos_cursor_set_id(132);
    pdos_cursor_update();
    CHECK(pdos_cursor_current()->gen != g0, "hidden: gen changed");
    g0 = pdos_cursor_current()->gen;
    pdos_cursor_set_id(131);
    pdos_cursor_update();
    CHECK(pdos_cursor_current()->gen == g0, "hidden again (other id): gen unchanged");
    pdos_cursor_set_id(129);
    go_a_frame();
    pdos_compose_set_wover(1);                          /* a window over the ready N scene: the A frame */
    pdos_cursor_update();
    CHECK(pdos_cursor_current()->gen != g0 && pdos_cursor_current()->w == torch->w,
          "the A frame: gen changed (another frame kind), the shape's own size (UX1)");
}

/* MODERN-44: the generation key (pdos_cursor.c: the shapes' generation, the machine, its DAC's gen and the DAC write
 * serial) gives the image of the full computation: the same inputs keep gen and pixels; a register written through
 * pdos_dac_set or directly with gen++, the serial alone (another DAC), the shapes' generation alone, and a reset that
 * brings the gen back to a value of the key with other registers each give the image of the DAC as it is.  The verify
 * mode compares every key decision with the comparisons (0 disagreements), and counts a write that breaks the contract
 * (no gen, no serial) as 1 disagreement, the fresh image used */
static void test_key_skip(void)
{
    const PdosShape *torch = pdos_shape(PDOS_SH_ICON, TORCH);
    const PdosCursorImg *c;
    uint64_t n = 0u, d = 0u;
    uint32_t g0;
    int usedi = -1;
    size_t k;
    fresh();
    if (torch == NULL) {
        CHECK(0, "no torch");
        return;
    }
    for (k = 0u; k < (size_t)torch->w * torch->h && usedi < 0; k++) {
        usedi = torch->px[k] != 0u ? torch->px[k] : -1;
    }
    set_distinct(&pdos_mn()->dac, 3);
    pdos_cursor_set_id(129);
    pdos_cursor_update();
    c = pdos_cursor_current();
    g0 = c->gen;
    pdos_cursor_update();
    pdos_cursor_update();
    CHECK(c->gen == g0 && image_matches(c, torch, &pdos_mn()->dac, 1), "key: the same inputs keep gen and pixels");
    pdos_dac_set(&pdos_mn()->dac, usedi, 10, 20, 30);
    pdos_cursor_update();
    CHECK(c->gen != g0 && image_matches(c, torch, &pdos_mn()->dac, 1), "key: entry %d through pdos_dac_set", usedi);
    g0 = c->gen;
    set_distinct(&pdos_mn()->dac, 5);
    pdos_cursor_update();
    CHECK(c->gen != g0 && image_matches(c, torch, &pdos_mn()->dac, 1), "key: a direct write with gen++");
    g0 = c->gen;
    pdos_dac_set(&pdos_ma()->dac, usedi, 1, 1, 1);
    pdos_cursor_update();
    CHECK(c->gen == g0 && image_matches(c, torch, &pdos_mn()->dac, 1),
          "key: the serial alone (the A machine's DAC): compared, the same image, gen unchanged");
    pdos_shapes_use_p98(NULL);
    pdos_cursor_update();
    CHECK(c->gen == g0 && image_matches(c, torch, &pdos_mn()->dac, 1),
          "key: the shapes' generation alone: compared, the same image, gen unchanged");
    /* the reset brings the gen back to 1; set_distinct makes it 2 again, the gen of a key taken after a reset */
    pdos_compose_reset();
    set_distinct(&pdos_mn()->dac, 7);
    pdos_cursor_update();
    g0 = c->gen;
    CHECK(pdos_mn()->dac.gen == 2u && image_matches(c, torch, &pdos_mn()->dac, 1), "key: after a reset, gen 2");
    pdos_compose_reset();
    set_distinct(&pdos_mn()->dac, 11);
    pdos_cursor_update();
    CHECK(pdos_mn()->dac.gen == 2u && c->gen != g0 && image_matches(c, torch, &pdos_mn()->dac, 1),
          "key: another reset and other registers at the same gen 2: the serial tells, the new image");
    /* the verify mode */
    present_verify_on = 1;
    obs_verify_reset();
    g0 = c->gen;
    pdos_cursor_update();
    pdos_cursor_update();
    pdos_cursor_update();
    obs_verify_counts(OBS_VFY_CURSOR, &n, &d);
    CHECK(n == (PDOS_OBS44 ? 3u : 0u) && d == 0u && c->gen == g0 && image_matches(c, torch, &pdos_mn()->dac, 1),
          "verify: %llu key decisions compared, %llu disagreements", (unsigned long long)n, (unsigned long long)d);
    pdos_mn()->dac.v[usedi][0] = (uint8_t)((pdos_mn()->dac.v[usedi][0] + 1u) & 63u);   /* no gen, no serial */
    pdos_cursor_update();
    obs_verify_counts(OBS_VFY_CURSOR, &n, &d);
    CHECK(n == (PDOS_OBS44 ? 4u : 0u) && d == (PDOS_OBS44 ? 1u : 0u) && c->gen != g0 &&
              image_matches(c, torch, &pdos_mn()->dac, 1),
          "verify: a write without gen or serial counted (%llu of %llu), the fresh image used", (unsigned long long)d,
          (unsigned long long)n);
    present_verify_on = 0;
    obs_verify_reset();
#if PDOS_OBS44
    /* without the verify mode the key decides alone: such a write (outside the contract) is not seen */
    g0 = c->gen;
    pdos_mn()->dac.v[usedi][1] = (uint8_t)((pdos_mn()->dac.v[usedi][1] + 1u) & 63u);
    pdos_cursor_update();
    CHECK(c->gen == g0 && !image_matches(c, torch, &pdos_mn()->dac, 1), "key: decided without the comparisons");
    pdos_dac_note_write(&pdos_mn()->dac);
    pdos_cursor_update();
    CHECK(c->gen != g0 && image_matches(c, torch, &pdos_mn()->dac, 1), "key: pdos_dac_note_write: the new image");
#endif
}

int main(int argc, char **argv)
{
    char dos[1100];
    char full[1100];
    long live0;
    if (argc < 3) {
        printf("usage: test_pdos_cursor <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    fresh();
    live0 = hh_live_allocs;
    test_closed_store();
    pdos_cursor_reset();
    CHECK(hh_set_dos_source(dos) == 0 && pdos_assets_open() == PDOS_OK, "the DOS copy opens: %s", pdos_assets_message());
    test_ids();
    test_scale_and_palette();
    test_gen();
    test_key_skip();                          /* MODERN-44 */
    pdos_cursor_reset();
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    fresh();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_cursor");
}
