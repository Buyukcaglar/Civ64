/*
 * seakey.h - civ64's accepted presentation change F360 (docs/FIDELITY.md): the map-square appearance key of an
 * Ocean square with a road or railroad, for ComputeTileAppearanceKey 1118:04B4 and RenderTileFromKey 1118:0000
 * (core/seg035_1110_p2_s.c) and their mirrors mw_key / mw_render_key (present/map/pmap_win.c).  Hand written.
 *
 * The original game lets a unit build roads and railroads on Ocean squares (a well known bug, kept playable).  Its
 * key of an Ocean square holds the coast's quarter sets in bits 4..12 (1118:07F6..0808) only when the square has no
 * road: with a road those bits hold the eight neighbours' road pairs (1118:077A..07F4), yet RenderTileFromKey still
 * reads the quarters from them (1118:004E..0059).  The original then draws coast pieces chosen by the roads (land
 * slivers in open sea, wrong shores next to land), and its tile cache keeps squares with different coasts apart only
 * by their roads.  civ64 draws such a square as its coast, then the roads over it, joined to its neighbours.
 *
 * The extended key of an Ocean square whose known improvements have a road.  Bits 30 and 21 are both set, and since
 * F360 ComputeTileAppearanceKey makes no other key with both (a land key has bit 30 clear, an Ocean key without
 * roads bit 21 clear; the original's own key of such a square, which had both, is no longer made):
 *   bits 0..7    the land mask before ComputeTileAppearanceKey's switch (1118:055B): bit k for direction k + 1
 *                (1 N .. 8 NW) when that neighbour is on the map and not Ocean
 *   bits 8..20   R: the eight road pairs (road, rail link) of directions 1..8 as base-3 digits, direction 1 the most
 *                significant (0 no road, 1 a road piece, 2 a railroad link); with no road neighbour R is 0 for a
 *                road and SEAKEY_RAIL_DOT for a railroad (the centre dot's colour, 1118:02F7)
 *   bit 21       1 (roads)
 *   bit 22       pollution            bits 23..26  the river mouths N, E, S, W (both as in the original key)
 *   bit 27       mine                 bit 28       special resource           bit 29       fortress
 *   bit 30       1 (Ocean)            bit 31       0 (Modern's PMOD_KEY_STILL stays free)
 * HasHut is 0 for Ocean (1110:1CEE), so the hut bit is not kept.  The key is a function of what the square shows and
 * different for different pictures, so the tile cache and the Modern TILE dictionary keep every coast apart.
 * RenderTileFromKey turns it back into the original key (seakey_classic) and takes the quarter sets from the mask
 * (seakey_quarters), so it draws with the original's calls, pieces and order.  Portable C99; the two readings of the
 * mask that are the game's own are in present/map/pmap_rules.c.
 */
#ifndef CIV_SEAKEY_H
#define CIV_SEAKEY_H

#include <stdint.h>

#define SEAKEY_FLAGS 0x40200000u    /* bit 30 Ocean and bit 21 roads: an extended key */
#define SEAKEY_RAIL_DOT 6561u       /* R of a railroad without a road neighbour (3^8: beyond every digit string) */

/* 1: the key is an extended Ocean-road key */
static inline int seakey_is(uint32_t key)
{
    return (key & SEAKEY_FLAGS) == SEAKEY_FLAGS;
}

/* present/map/pmap_rules.c; only bits 0..7 of `mask` count (so an extended key is its own mask): the number 1..6 of the
 * picture that shows a land mask's whole coast, 0 when the coast is made of quarters; and the four quarters' pictures,
 * three bits each from the north-west clockwise as RenderTileFromKey reads them, 0 with a whole picture */
uint32_t seakey_whole(uint32_t mask);
uint32_t seakey_quarters(uint32_t mask);

/* the extended key of an Ocean square with a road: `classic` is ComputeTileAppearanceKey's original key, `mask` the
 * land mask of its neighbour scan */
static inline uint32_t seakey_make(uint32_t classic, uint32_t mask)
{
    uint32_t r = 0u;
    uint32_t any = 0u;
    int d;
    for (d = 1; d <= 8; d++) {
        uint32_t pair = (classic >> (20 - 2 * d)) & 3u;      /* direction 1: bits 19..18 */
        r = r * 3u + (pair == 3u ? 2u : (pair == 2u ? 1u : 0u));
        any |= pair;
    }
    if (any == 0u && (classic & 0x00100000u) != 0u) {
        r = SEAKEY_RAIL_DOT;
    }
    return SEAKEY_FLAGS | (classic & 0x07C00000u) | ((classic >> 3) & 1u) << 27 | ((classic >> 2) & 1u) << 28 |
           (classic & 1u) << 29 | r << 8 | (mask & 0xFFu);
}

/* the original key an extended key stands for, with the square's whole-square coast and its road pairs; bits 4..12
 * hold road pairs, as in the original (the quarter sets: seakey_quarters) */
static inline uint32_t seakey_classic(uint32_t key)
{
    uint32_t r = (key >> 8) & 0x1FFFu;
    uint32_t rail = 0u;
    uint32_t field = 0u;
    int d;
    if (r == SEAKEY_RAIL_DOT) {
        rail = 1u;
        r = 0u;
    }
    for (d = 8; d >= 1; d--) {
        uint32_t digit = r % 3u;
        r /= 3u;
        if (digit != 0u) {
            field |= (digit == 2u ? 3u : 2u) << (20 - 2 * d);
            rail |= (uint32_t)(digit == 2u);
        }
    }
    return 0x40000000u | seakey_whole(key) << 27 | (key & 0x07C00000u) | 0x00200000u | rail << 20 | field |
           ((key >> 27) & 1u) << 3 | ((key >> 28) & 1u) << 2 | ((key >> 29) & 1u);
}

#endif
