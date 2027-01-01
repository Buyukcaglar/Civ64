/*
 * psnes_names.c - the SNES graphics' Japanese in place of the core's Zulus (psnes_names.h;
 * docs/snes-graphics-record.md 42).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "pamiga_core.h"
#include "psnes_names.h"
#include "psnes_play.h"
#include "w16_obs.h"

#define NAME_TABLE 0x080000u            /* C8:0000: the names' word table (offsets in bank C8) */
#define NAME_LEADER 23                  /* "Ieyasu": the ninth tribe's leader */
#define NAME_CITY 162                   /* "Tokyo" .. "Kamakura": the ninth tribe's cities */
#define LIST_CITIES 0x87                /* the core's city names' resource list */
#define FROM_INIT 0x11E804DFu           /* GetIndCString's return in InitGraphicsAndNameTables (11E8:04DA) */
#define WORK 1024                       /* psnes_fold's room */

static struct {
    char leader[PSNES_NAMES_LEN];                       /* the edition's, "" without the cartridge */
    char city[PSNES_NAMES_CITIES][PSNES_NAMES_LEN];
    char core[PSNES_NAMES_CITIES][PSNES_NAMES_LEN];     /* the core's defaults, "" not known */
} g;

/* the cartridge's name `index` (FFh-ended) as text, its codes back to the characters psnes_font_code gives them */
static void cart_name(const uint8_t *rom, int index, char *out, size_t cap)
{
    uint32_t at = NAME_TABLE + 2u * (uint32_t)index, t;
    size_t n, w = 0u;
    int c;
    t = NAME_TABLE | (uint32_t)(rom[at] | rom[at + 1u] << 8);
    for (n = 0u; n < 32u && rom[t + n] != 0xFFu; n++) {
        unsigned code = rom[t + n];
        for (c = code == 0u ? ' ' : 0x21; c < 0x7F && code != 0u && psnes_font_code(c) != code; c++) {
        }
        if (c < 0x7F && w + 1u < cap) out[w++] = (char)c;
    }
    out[w] = '\0';
}

void psnes_names_init(const uint8_t *rom)
{
    int i;
    memset(g.leader, 0, sizeof g.leader);
    memset(g.city, 0, sizeof g.city);
    if (rom == NULL) return;
    cart_name(rom, NAME_LEADER, g.leader, sizeof g.leader);
    for (i = 0; i < PSNES_NAMES_CITIES; i++) cart_name(rom, NAME_CITY + i, g.city[i], sizeof g.city[i]);
}

void psnes_names_defaults(const char names[PSNES_NAMES_CITIES][PSNES_NAMES_LEN])
{
    int i;
    for (i = 0; i < PSNES_NAMES_CITIES; i++) {
        memcpy(g.core[i], names[i], PSNES_NAMES_LEN);
        g.core[i][PSNES_NAMES_LEN - 1] = '\0';
    }
}

void psnes_names_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    char names[PSNES_NAMES_CITIES][PSNES_NAMES_LEN];
    uint8_t raw[32];
    int i;
    if (p->id != OBS_P_GetIndCString || p->ra != FROM_INIT || w16q_arg16(p, 0) != LIST_CITIES ||
        w16q_arg16(p, 1) != PSNES_NAMES_FIRST + PSNES_NAMES_CITIES)
        return;
    for (i = 0; i < PSNES_NAMES_CITIES; i++) {
        size_t n;
        if (w16q_read((vptr_t)(PA_g_cityNames + 32u * (unsigned)(PSNES_NAMES_FIRST + i)), raw, 32) != 32) return;
        for (n = 0u; n < 31u && raw[n] != 0u; n++) {
        }
        if (n >= PSNES_NAMES_LEN) n = 0u;               /* a longer name is never matched */
        memcpy(names[i], raw, n);
        names[i][n] = '\0';
    }
    psnes_names_defaults(names);
#else
    (void)p;
#endif
}

static int letter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

/* the word at s[at] (a whole word) that is swapped, its replacement and its length; NULL: none */
static const char *swap_of(const char *s, size_t at, size_t *len)
{
    static const char *const k_from[] = {"Zulus", "ZULUS", "Zulu", "ZULU", "Shaka"};
    static const char *const k_to[] = {"Japanese", "JAPANESE", "Japanese", "JAPANESE", NULL};
    size_t i, n;
    if (at > 0u && letter(s[at - 1u])) return NULL;
    for (i = 0u; i < sizeof k_from / sizeof k_from[0]; i++) {
        n = strlen(k_from[i]);
        if (strncmp(s + at, k_from[i], n) != 0 || letter(s[at + n])) continue;
        if (k_to[i] == NULL && g.leader[0] == '\0') continue;
        *len = n;
        return k_to[i] != NULL ? k_to[i] : g.leader;
    }
    for (i = 0u; i < PSNES_NAMES_CITIES; i++) {
        n = strlen(g.core[i]);
        if (n == 0u || g.city[i][0] == '\0' || strncmp(s + at, g.core[i], n) != 0 || letter(s[at + n])) continue;
        *len = n;
        return g.city[i];
    }
    return NULL;
}

size_t psnes_names_swap(char *s, size_t cap)
{
    size_t at = 0u, len;
    if (s == NULL || cap == 0u) return 0u;
    len = strlen(s);
    while (at < len) {
        size_t from, to;
        const char *r = swap_of(s, at, &from);
        if (r == NULL) {
            at++;
            continue;
        }
        to = strlen(r);
        if (len - from + to > cap - 1u) {                  /* cut to cap: what follows the word first */
            size_t keep = cap - 1u > at + to ? cap - 1u - at - to : 0u;
            if (len - at - from > keep) len = at + from + keep;
            if (at + to > cap - 1u) to = cap - 1u - at;
        }
        memmove(s + at + to, s + at + from, len - at - from);
        memcpy(s + at, r, to);
        len = len - from + to;
        s[len] = '\0';
        at += to;
    }
    return len;
}

size_t psnes_fold(const uint8_t *src, size_t n, uint8_t *out, size_t cap)
{
    char work[WORK];
    size_t len = pdos_fold(src, n, (uint8_t *)work, sizeof work - 1u);
    work[len] = '\0';
    len = psnes_names_swap(work, sizeof work);
    if (len > cap) len = cap;
    memcpy(out, work, len);
    if (len < cap) out[len] = '\0';
    return len;
}
