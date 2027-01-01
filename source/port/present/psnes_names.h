/*
 * psnes_names.h - the SNES graphics' Japanese in place of the core's Zulus (the user's direction of 2026-11-02;
 * docs/snes-graphics-record.md 42).
 *
 * The SNES edition has the Japanese where the DOS and Windows game has the Zulus (its ninth tribe: the country
 * "Japan", C8 name 8; the leader "Ieyasu", C8 name 23; the cities Tokyo .. Kamakura, C8 names 162..177), with their
 * own pictures.  With the SNES graphics the core's texts read for the SNES screens have the Zulus' words swapped for
 * the edition's: "Zulus" and "Zulu" (and their capitals) become "Japanese", "Shaka" the edition's leader, and each of
 * the core's sixteen default Zulu city names (its names 128..143, resource list 87h: the ninth tribe's block) the
 * edition's city of the same place in its list.  Whole words only; a city the player renamed keeps its name.  The
 * core's own data, saves and rules are untouched (the swap is the drawing's only).
 *
 * The edition's names are decoded from the user's cartridge (psnes_names_init); the core's defaults are taken as the
 * core makes its name table (InitGraphicsAndNameTables 11E8:0337: GetIndCString(87h, i) into g_cityNames[i]; at the
 * call for 144 the names 128..143 are in place).  Portable C; the capture runs under the observer only.
 */
#ifndef CIV_PSNES_NAMES_H
#define CIV_PSNES_NAMES_H
#include <stddef.h>
#include <stdint.h>
#include "observe.h"

#define PSNES_NAMES_CITIES 16           /* a tribe's city names */
#define PSNES_NAMES_FIRST 128           /* the core's Zulu city names: 128..143 */
#define PSNES_NAMES_LEN 16              /* a name's room with its NUL */

/* the edition's leader and cities decoded from rom (the C8 name table); without rom only the tribe's words swap */
void psnes_names_init(const uint8_t *rom);
/* the core's default Zulu city names: names[i] for the core's name PSNES_NAMES_FIRST + i (empty: none) */
void psnes_names_defaults(const char names[PSNES_NAMES_CITIES][PSNES_NAMES_LEN]);
/* the capture of the core's defaults (GetIndCString's entry from InitGraphicsAndNameTables) */
void psnes_names_probe(const ObsProbe *p);
/* s (NUL-ended, at most cap bytes with the NUL) with the Zulus' words swapped for the edition's in place, the result
 * cut to cap - 1; its length */
size_t psnes_names_swap(char *s, size_t cap);
/* pdos_fold's text (src, n bytes, folded into out, at most cap bytes) with the swap; the length (out NUL-ended when
 * cap > the length) */
size_t psnes_fold(const uint8_t *src, size_t n, uint8_t *out, size_t cap);
#endif
