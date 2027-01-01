/*
 * psnes_zoom.h - the SNES graphics' world for the map's zoom levels out (OPT-GFX-SNES-04; docs/snes-graphics-record.md
 * 15).
 *
 * At a level out the map layer (map/pmap_layer.c) shows the world beyond the core's view: the Windows profile's from
 * its world canvas G_win (map/pmap_world.c), the SNES graphics' from this one.  It holds the whole world as indices of
 * the art's table (psnes_map.h; each SNES pixel 2 x 2, a square the core's 32 x 32, the play frame's scale), drawn
 * from the core's latest map snapshot as the play frame draws its client (psnes_play.c): each square composed with
 * its top unit, then the city names under their squares in the in-game font.  Portable C; drawn under the observer
 * only.
 */
#ifndef CIV_PSNES_ZOOM_H
#define CIV_PSNES_ZOOM_H
#include <stdint.h>

#include "psnes_map.h"

#if CIV_OBSERVER
struct PmapSrc;
/* The world brought up to date with snapshot s (the play frame's: its viewer mask applied); rom: the cartridge image
 * (the in-game font).  The squares drawn again (0: nothing changed), -1 without its memory.  The map layer is damaged
 * over them (pmap_snes_damage, every east-west copy). */
int psnes_zoom_update(const PsnesMapArt *a, const uint8_t *rom, const struct PmapSrc *s);
#endif
/* the world's indices (PMAP_WORLD_W x PMAP_WORLD_H), NULL before its first update */
const uint8_t *psnes_zoom_world(void);
void psnes_zoom_free(void);
#endif
