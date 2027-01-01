/*
 * pdos_ega.c - the EGA driver's colours (pdos_ega.h; docs/dos/EGA-DRIVER.md 2.4, 2.5, 4.2).
 */
#include <stddef.h>
#include <string.h>

#include "pdos_assets.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_ega.h"
#include "pdos_shapes98.h"
#include "pdos_tables.h"

/* the root's map for G#27 (O2:020E with DGROUP:19FE, PALETTE.md 2.1): 16 map bytes and the border byte */
static const PdosTableDesc g_map_desc = {
    PDOS_SP_ROOT, 0u, PDOS_TK_BYTES, PDOS_TS_NONE, PDOS_DGROUP_SEG, 0x19FEu, PDOS_EGA_REGS, 1u, 0u, 0u,
    0u, 0u, "EGA_PALETTE_MAP", "O2:020E"};

/* err := a + b + c, cut to n - 1 characters (present/dos has no stdio) */
static void say(char *err, size_t n, const char *a, const char *b, const char *c)
{
    const char *part[3];
    size_t k = 0u;
    int i;
    part[0] = a;
    part[1] = b;
    part[2] = c;
    if (n == 0u) {
        return;
    }
    for (i = 0; i < 3; i++) {
        size_t m = strlen(part[i]);
        if (m > n - 1u - k) {
            m = n - 1u - k;
        }
        memcpy(err + k, part[i], m);
        k += m;
    }
    err[k] = '\0';
}

void pdos_ega_table_init(PdosEgaTable *t)
{
    memset(t, 0, sizeof *t);
}

void pdos_ega_table_load(PdosEgaTable *t, const PdosPic *p)
{
    uint32_t i;
    t->on = 0u;                                  /* E:0000:04D6, the null call R:0000:1096 */
    if (p == NULL || !p->has_e0 || p->e0_bad) {
        return;
    }
    t->on = 1u;                                  /* E:0000:0500 */
    for (i = 0u; i < p->e0_n; i++) {             /* E:0000:052A..0539: ror al 4 / and ax 0F0Fh / stosw */
        t->pair[p->e0_first + i][0] = (uint8_t)(p->e0[i] >> 4);
        t->pair[p->e0_first + i][1] = (uint8_t)(p->e0[i] & 0x0Fu);
    }
}

int pdos_ega_fill(uint8_t c, uint8_t *hi, uint8_t *lo)
{
    if (c == 0x80u || c == 0xFFu) {              /* data:0482: 80h -> 23h, FFh -> FEh */
        *hi = c == 0x80u ? 2u : 0x0Fu;
        *lo = c == 0x80u ? 3u : 0x0Eu;
        return 1;
    }
    *hi = (uint8_t)(c & 0x0Fu);
    *lo = *hi;
    return 0;
}

void pdos_ega_regs_bios(uint8_t reg[PDOS_EGA_REGS])
{
    int i;
    for (i = 0; i < PDOS_EGA_COLOURS; i++) {
        reg[i] = pdos_ega_reg((uint8_t)i);
    }
    reg[PDOS_EGA_COLOURS] = 0u;
}

void pdos_ega_regs_map(uint8_t reg[PDOS_EGA_REGS], const uint8_t map[PDOS_EGA_REGS])
{
    int i;
    for (i = 0; i < PDOS_EGA_REGS; i++) {
        reg[i] = pdos_ega_reg(map[i]);
    }
}

int pdos_ega_regs_root(uint8_t reg[PDOS_EGA_REGS])
{
    const PdosImage *img = pdos_assets_image();
    const uint8_t *p = NULL;
    const char *why = "";
    uint32_t len = 0u;
    pdos_ega_regs_bios(reg);
    if (img == NULL || !pdos_table_resolve(&g_map_desc, img, &p, &len, &why) || len != PDOS_EGA_REGS) {
        return -1;
    }
    pdos_ega_regs_map(reg, p);
    return 0;
}

void pdos_ega_rgb6(uint8_t reg, uint8_t rgb6[3])
{
    uint8_t i = (reg & 0x10u) != 0u ? 0x15u : 0u;
    rgb6[0] = (uint8_t)(((reg & 4u) != 0u ? 0x2Au : 0u) + i);
    rgb6[1] = (uint8_t)(((reg & 2u) != 0u ? 0x2Au : 0u) + i);
    rgb6[2] = (uint8_t)(((reg & 1u) != 0u ? 0x2Au : 0u) + i);
    if ((reg & 0x17u) == 6u) {
        rgb6[1] = 0x15u;                         /* brown */
    }
}

static uint8_t g_p98_rgb4[16][3];             /* OPT-GFX-PC98-04: BASE.PIC's palette (pdos_ega_set_p98) */
static int g_p98_on;

void pdos_ega_dac(PdosDac *d, const uint8_t reg[PDOS_EGA_REGS])
{
    int i;
    int c;
    memset(d->v, 0, sizeof d->v);
    for (i = 0; i < PDOS_EGA_COLOURS; i++) {
        pdos_ega_rgb6(reg[i], d->v[i]);
    }
    for (i = 0; g_p98_on && i < 16; i++) {
        for (c = 0; c < 3; c++) {
            d->v[PDOS_P98_MAP_DAC + (uint32_t)i][c] = (uint8_t)((63u * (g_p98_rgb4[i][c] & 0x0Fu) + 7u) / 15u);
        }
    }
    d->gen++;
}

int pdos_ega_p98_on(void)
{
    return g_p98_on;
}

void pdos_ega_set_p98(const uint8_t rgb4[16][3])
{
    PdosMach *a = pdos_ma();
    g_p98_on = rgb4 != NULL;
    if (rgb4 != NULL) {
        memcpy(g_p98_rgb4, rgb4, sizeof g_p98_rgb4);
    }
    if (a->vga == 0u && a->p98 == 0u) {
        pdos_ega_dac(&a->dac, a->ega_reg);
    }
}

void pdos_ega_mode(PdosMach *m, int on)
{
    m->vga = (uint8_t)(on == 0);
    if (on != 0 && m->p98 == 0u) {               /* OPT-GFX-PC98-03: the PC-98 driver's DAC holds the PC-98 palettes */
        pdos_ega_dac(&m->dac, m->ega_reg);
    } else {
        m->shown = 0u;                           /* MGRAPHIC shows page 0 only */
    }
}

void pdos_ega_set_map(PdosMach *m, const uint8_t map[PDOS_EGA_REGS])
{
    pdos_ega_regs_map(m->ega_reg, map);
    if (m->vga == 0u && m->p98 == 0u) {
        pdos_ega_dac(&m->dac, m->ega_reg);
    }
}

int pdos_ega_active(void)
{
    return pdos_ma()->vga == 0u;
}

void pdos_ega_select(int on)
{
    pdos_ega_mode(pdos_mn(), on);
    pdos_ega_mode(pdos_ma(), on);
}

void pdos_ega_root_map(PdosMach *m)
{
    if (m->vga != 0u || m->p98 != 0u) {         /* OPT-GFX-PC98-03: no EGA registers on the PC-98 driver */
        return;
    }
    if (pdos_ega_regs_root(m->ega_reg) != 0) {
        pdos_diag_note(PDOS_DIAG_TABLE);
    }
    pdos_ega_dac(&m->dac, m->ega_reg);
}

void pdos_ega_chunks(PdosMach *m, const PdosPic *pic)
{
    if (m->vga == 0u) {
        pdos_ega_table_load(&m->ega_table, pic);
    }
}

int pdos_ega_admit(char *err, size_t n)
{
    uint8_t reg[PDOS_EGA_REGS];
    int id;
    if (n > 0u) {
        err[0] = '\0';
    }
    if (pdos_assets_status() != PDOS_OK) {
        say(err, n, "DOS EGA needs the DOS game's files: ", pdos_assets_message(), "");
        return -1;
    }
    for (id = 0; id < PDOS_F_COUNT; id++) {
        const PdosPin *pin = &pdos_pins[id];
        const PdosPic *p;
        if (pin->use != PDOS_USE_REQ || (pin->kind != PDOS_K_PIC && pin->kind != PDOS_K_PAL)) {
            continue;
        }
        p = pdos_pic(id);
        if (p == NULL || p->e0_bad) {
            say(err, n, "DOS EGA: ", pin->name, "'s EGA colour table (its E0 chunk) is malformed.");
            return -1;
        }
    }
    if (pdos_ega_regs_root(reg) != 0) {
        say(err, n, "DOS EGA: the DOS program does not give its palette map (DGROUP:19FE).", "", "");
        return -1;
    }
    return 0;
}
