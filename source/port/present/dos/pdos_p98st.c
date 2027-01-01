/*
 * pdos_p98st.c - the PC-98 edition's files for the PC-98 driver (pdos_p98st.h; OPT-GFX-PC98-03).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pbuilt.h"
#include "pdos_assets.h"
#include "pdos_common.h"
#include "pdos_p98st.h"
#include "pdos_pal.h"                         /* MODERN-44: pdos_dac_note_write */
#include "sha256.h"

static int g_open;
static struct {
    PdosP98Pic pic[PDOS_P98_PINS];        /* the pictures (px into pixels); zero for a sprite file */
    uint8_t *raw[PDOS_P98_PINS];          /* the sprite files' and the text's bytes (host_alloc); NULL for a picture */
    uint8_t *pixels;                      /* the pictures' pixels, PDOS_P98_PX each, in pin order */
} g;

static int up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

static int find(const char *name)
{
    int i;
    for (i = 0; name != NULL && i < (int)PDOS_P98_PINS; i++) {
        const char *a = pdos_p98_pins[i].name;
        const char *b = name;
        while (*a != '\0' && up((unsigned char)*b) == *a) {
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0') {
            return i;
        }
    }
    return -1;
}

void pdos_p98_store_close(void)
{
    uint32_t i;
    for (i = 0u; i < PDOS_P98_PINS; i++) {
        if (g.raw[i] != NULL) {
            host_free(g.raw[i]);
        }
    }
    if (g.pixels != NULL) {
        host_free(g.pixels);
    }
    memset(&g, 0, sizeof g);
    g_open = 0;
}

int pdos_p98_store_open(PdosP98Read read, void *ctx, const char **bad)
{
    uint8_t *scratch;
    uint32_t i;
    uint32_t pics = 0u;
    uint32_t j = 0u;
    pdos_p98_store_close();
    if (bad != NULL) {
        *bad = "";
    }
    if (read == NULL || (pbuilt_editions() & PBUILT_PC98) == 0u) {
        return 0;
    }
    for (i = 0u; i < PDOS_P98_PINS; i++) {
        pics += pdos_p98_pins[i].pic;
    }
    g.pixels = (uint8_t *)host_alloc((size_t)pics * PDOS_P98_PX);
    scratch = (uint8_t *)host_alloc(PDOS_P98_BUF);
    for (i = 0u; i < PDOS_P98_PINS; i++) {
        const PdosP98Pin *pin = &pdos_p98_pins[i];
        char hex[65];
        uint8_t *buf;
        int ok;
        if (read(ctx, pin->name, NULL, 0u) != (int)pin->size) {
            break;
        }
        buf = (uint8_t *)host_alloc(pin->size);
        ok = read(ctx, pin->name, buf, pin->size) == (int)pin->size;
        if (ok) {
            sha256_hex(buf, pin->size, hex);
            ok = memcmp(hex, pin->sha256, 64u) == 0;
        }
        if (ok && pin->pic) {
            ok = pdos_p98_pic_decode(buf, pin->size, &g.pic[i], scratch) == PDOS_D_OK;
            if (ok) {
                memcpy(g.pixels + (size_t)j * PDOS_P98_PX, scratch, PDOS_P98_PX);
                g.pic[i].px = g.pixels + (size_t)j * PDOS_P98_PX;
                j++;
            }
            host_free(buf);
            buf = NULL;
        }
        if (!ok) {
            if (buf != NULL) {
                host_free(buf);
            }
            break;
        }
        g.raw[i] = buf;
    }
    host_free(scratch);
    if (i < PDOS_P98_PINS) {
        if (bad != NULL) {
            *bad = pdos_p98_pins[i].name;
        }
        pdos_p98_store_close();
        return 0;
    }
    g_open = 1;
    return 1;
}

int pdos_p98_store_ready(void)
{
    return g_open;
}

const PdosP98Pic *pdos_p98_pic(const char *name)
{
    int i = g_open ? find(name) : -1;
    if (i < 0 || !pdos_p98_pins[i].pic) {
        pdos_diag_note(g_open ? PDOS_DIAG_FILE : PDOS_DIAG_CLOSED);
        return NULL;
    }
    return &g.pic[i];
}

const uint8_t *pdos_p98_file(const char *name, uint32_t *len)
{
    int i = g_open ? find(name) : -1;
    *len = 0u;
    if (i < 0 || pdos_p98_pins[i].pic) {
        pdos_diag_note(g_open ? PDOS_DIAG_FILE : PDOS_DIAG_CLOSED);
        return NULL;
    }
    *len = pdos_p98_pins[i].size;
    return g.raw[i];
}

/* the scenes whose PC-98 picture has another name (docs/pc98-graphics-record.md 4.3) */
static const struct {
    const char *dos;
    const char *p98;
} g_alias[] = {
    {"CUSTOM.PIC", "CHANGE.PIC"},    /* Customize World: OVL07 25F8 loads change.pic (CUSTOM.PIC is not named) */
};

const PdosP98Pic *pdos_p98_pic_for(const PdosPic *dos)
{
    int id = pdos_pic_file_id(dos);
    size_t i;
    if (id < 0) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return NULL;
    }
    for (i = 0; i < sizeof g_alias / sizeof g_alias[0]; i++) {
        if (strcmp(pdos_pins[id].name, g_alias[i].dos) == 0) {
            return pdos_p98_pic(g_alias[i].p98);
        }
    }
    return pdos_p98_pic(pdos_pins[id].name);
}

void pdos_p98_dac_rgb4(PdosDac *dac, const uint8_t rgb4[16][3])
{
    int i;
    int c;
    for (i = 0; i < 16; i++) {
        for (c = 0; c < 3; c++) {
            dac->v[i][c] = (uint8_t)((63u * (rgb4[i][c] & 0x0Fu) + 7u) / 15u);
        }
    }
    pdos_dac_note_write(dac);                 /* the gen and (MODERN-44) the DAC write serial */
}

void pdos_p98_dac(PdosDac *dac, const PdosP98Pic *q)
{
    pdos_p98_dac_rgb4(dac, q->rgb4);
}

void pdos_p98_rgb4_of_dac(const PdosDac *dac, uint8_t rgb4[16][3])
{
    int i;
    int c;
    for (i = 0; i < 16; i++) {
        for (c = 0; c < 3; c++) {
            uint32_t v = (15u * (dac->v[i][c] & 0x3Fu) + 31u) / 63u;
            rgb4[i][c] = (uint8_t)(v > 15u ? 15u : v);
        }
    }
}

void pdos_p98_fade_begin(uint8_t cur[16][3], uint8_t err[16][3], const uint8_t pal[16][3], int out)
{
    if (out) {
        memcpy(cur, pal, 16u * 3u);                 /* 06EF..0701 */
    } else {
        memset(cur, 0, 16u * 3u);                   /* 0822..082B */
    }
    memset(err, 15, 16u * 3u);                      /* 0706..0712, 0831..083D */
}

void pdos_p98_fade_pass(uint8_t cur[16][3], uint8_t err[16][3], const uint8_t pal[16][3], int out)
{
    int i;
    int k;
    for (i = 0; i < 16; i++) {                      /* 0778..07E9 (out), 089F..0910 (in) */
        for (k = 0; k < 3; k++) {
            int e = (int)err[i][k] - (int)pal[i][k];
            if (e < 0) {
                e += 15;
                cur[i][k] = (uint8_t)(out ? cur[i][k] - 1u : cur[i][k] + 1u);
            }
            err[i][k] = (uint8_t)e;
        }
    }
}
