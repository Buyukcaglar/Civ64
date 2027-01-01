/*
 * test_psnes_names.c - the SNES graphics' Japanese in place of the core's Zulus (docs/snes-graphics-record.md 42):
 * the tribe's words, the leader and the default cities swapped as whole words, a renamed city kept, the cut to the
 * room, without the cartridge only the tribe's words, the fold with the swap.
 * No byte of the cartridge is in the repository: the name table is written here in the font's codes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/psnes_names.h"
#include "../present/psnes_play.h"
#include "pdos_check.h"

#define ROM_SIZE 0x90000u

static uint8_t *g_rom;
static uint32_t g_at = 0x080400u;

/* name `index` of the C8 table: text t in the font's codes, FFh-ended */
static void put_name(int index, const char *t)
{
    uint32_t w = 0x080000u + 2u * (uint32_t)index;
    g_rom[w] = (uint8_t)g_at;
    g_rom[w + 1u] = (uint8_t)(g_at >> 8);
    for (; *t != '\0'; t++) g_rom[g_at++] = (uint8_t)(*t == ' ' ? 0u : psnes_font_code(*t));
    g_rom[g_at++] = 0xFFu;
}

static int swapped(const char *in, size_t cap, const char *want)
{
    char s[128];
    size_t n;
    (void)snprintf(s, sizeof s, "%s", in);
    n = psnes_names_swap(s, cap);
    if (strcmp(s, want) != 0 || n != strlen(s)) {
        printf("  '%s' -> '%s' (want '%s')\n", in, s, want);
        return 0;
    }
    return 1;
}

int main(void)
{
    static const char *const k_core[PSNES_NAMES_CITIES] = {"Alpha", "Beta", "Gamma", "Delta", "Eps", "Zeta",
                                                           "Eta", "Theta", "Iota", "Kappa", "Lambda", "Mu",
                                                           "Nu", "Xi", "Omicron", "Pi"};
    static const char *const k_cart[PSNES_NAMES_CITIES] = {"Tokyo", "Kyoto", "Osaka", "Nagoya", "Yokohama", "Kobe",
                                                           "Fukuoka", "Sendai", "Kanazawa", "Sapporo",
                                                           "Matsuyama", "Akita", "Hiroshima", "Nagasaki", "Nara",
                                                           "Kamakura"};
    char core[PSNES_NAMES_CITIES][PSNES_NAMES_LEN];
    uint8_t out[64];
    size_t n;
    int i;
    g_rom = (uint8_t *)calloc(1, ROM_SIZE);
    if (g_rom == NULL) return 2;

    psnes_names_init(NULL);
    memset(core, 0, sizeof core);
    psnes_names_defaults(core);
    CHECK(swapped("The Zulus are coming.", 128u, "The Japanese are coming.") &&
              swapped("A ZULU Legion; Zulu Diplomats", 128u, "A JAPANESE Legion; Japanese Diplomats") &&
              swapped("Shaka of the Zulus", 128u, "Shaka of the Japanese"),
          "without the cartridge: the tribe's words only (the leader kept)");
    CHECK(swapped("Zulusia Zulul aZulu", 128u, "Zulusia Zulul aZulu"), "only whole words");

    put_name(23, "Ieyasu");
    for (i = 0; i < PSNES_NAMES_CITIES; i++) {
        put_name(162 + i, k_cart[i]);
        (void)snprintf(core[i], sizeof core[i], "%s", k_core[i]);
    }
    psnes_names_init(g_rom);
    psnes_names_defaults(core);
    CHECK(swapped("Shaka of the Zulus", 128u, "Ieyasu of the Japanese") && swapped("SHAKA", 128u, "SHAKA"),
          "the leader from the cartridge's name 23 (as the core writes it)");
    CHECK(swapped("Alpha", 128u, "Tokyo") && swapped("Pi builds", 128u, "Kamakura builds") &&
              swapped("Omicron, Iota.", 128u, "Nara, Kanazawa."),
          "the core's default cities as the cartridge's 162..177 in their order");
    CHECK(swapped("Alphaville", 128u, "Alphaville") && swapped("Pine", 128u, "Pine"),
          "a renamed city (another word) kept");
    CHECK(swapped("Zulus", 6u, "Japan") && swapped("Zulus win", 10u, "Japanese ") && swapped("x Zulu", 4u, "x J"),
          "the result cut to the room");
    n = psnes_fold((const uint8_t *)"The Zulus' Alpha", 16u, out, sizeof out);
    CHECK(n == strlen("The Japanese' Tokyo") && strcmp((const char *)out, "The Japanese' Tokyo") == 0,
          "the fold with the swap: '%s'", (const char *)out);
    n = psnes_fold((const uint8_t *)"Zulus", 5u, out, 4u);
    CHECK(n == 4u && memcmp(out, "Japa", 4u) == 0, "the fold cut to its room");
    free(g_rom);
    return pdos_check_finish("test_psnes_names");
}
