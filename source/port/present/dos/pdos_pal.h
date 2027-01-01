/*
 * pdos_pal.h - DOS palettes: the 6-to-8-bit rule, DAC loads and splices, fade arithmetic, cycling
 * slots, the scene recipes and the play palette (extension D4a; design docs/verify/ext-d1-draft-B.md
 * 5; docs/dos/PALETTE.md).  Values stay 6-bit everywhere (E.6); the conversion to 8 bits happens only
 * at composition (pdos_dac_to_rgb8).  The step clock of a fade, the batch size and the rate and
 * countdown of a cycling slot are area C's (C.5.2); this module is the arithmetic and the colours.
 * Pure: no emulation, no clock.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_PAL_H
#define PDOS_PAL_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"

/* ---- 5.1 the 6-to-8-bit rule -------------------------------------------------------------------- */
/* Choice B1: v8 = (v * 255 + 31) / 63, round to nearest (63 is odd: no ties) */
extern const uint8_t pdos_v8[64];

/* ---- 5.2 DAC state, loads and splices ----------------------------------------------------------- */
/* all 256 entries black (the screen after the mode set, before any picture palette: PALETTE 5) */
void pdos_dac_clear(PdosDac *d);
/* R:1DC4:0698 / INT 10h AX=1010h: one register (6-bit components; masked to 6 bits) */
void pdos_dac_set(PdosDac *d, int index, int r, int g, int b);
/* G#28 LoadPaletteBlock G:0000:0162: a picture's M0 triples to first..last; nothing for a picture
 * without an M0 chunk (or NULL) */
void pdos_dac_load_m0(PdosDac *d, const PdosPic *pic);
/* the 768 bytes of the chunk data as entries 0..255, whatever first and last say: the fade target
 * of R:0000:04AA (DGROUP:BA06 := 768 bytes from the block + 6); entries past the chunk are zero.
 * Nothing for a picture without an M0 chunk. */
void pdos_dac_from_m0(PdosDac *d, const PdosPic *pic);
/* entries first..last from 3 bytes each (6-bit values) */
void pdos_dac_load_raw(PdosDac *d, int first, int last, const uint8_t *rgb6);
/* entries first..last of src copied into d (the splices) */
void pdos_dac_copy_range(PdosDac *d, const PdosDac *src, int first, int last);
/* 256 entries of 6-bit values to 8-bit R, G, B through pdos_v8 */
void pdos_dac_to_rgb8(const PdosDac *d, uint8_t rgb8[768]);
/* every entry (r, g, b): the target of R:0000:04D4 (every call site passes 0, 0, 0) */
void pdos_dac_fill(PdosDac *d, int r, int g, int b);
/* MODERN-44: the DAC write serial, bumped with every product write of any DAC's registers: each writer above (with
 * the DAC's own gen), pdos_dac_note_write (a writer outside this file, also the gen) and pdos_dac_note_reset (a
 * machine's reset, which sets its gen to 1 again).  A DAC's gen together with this serial unchanged since a reading:
 * no register of that DAC changed (pdos_cursor.c's key; a gen alone can repeat after a reset) */
uint32_t pdos_dac_serial(void);
void pdos_dac_note_write(PdosDac *d);
void pdos_dac_note_reset(void);

/* R:1DC4:047D (VGA): a .PAL's chunk with the first 48 data bytes (entries 0..15) replaced by the
 * saved interface colours (DGROUP:6B34), loaded with G#28, then entry 45 set to (51, 39, 25)
 * through R:1DC4:0698 (R:1DC4:04C1..04D2).  `iface` NULL: the chunk as stored. */
void pdos_recipe_pedia(PdosDac *d, const PdosPic *pal, const uint8_t iface[48]);
/* O5:16CA..16F3: the saved interface colours: the first 48 data bytes of SP256.PAL */
void pdos_iface_save(uint8_t iface[48], const PdosPic *sp256_pal);
/* O8:0687..0696 and O8:0B13..0B1D: DAC 253 set to the fixed grey (61, 61, 61) (O19:1698 sets it to
 * (3, 3, 3)) */
void pdos_recipe_grey253(PdosDac *d, int level);
/* O8:0AF0..0B1D: the civilopedia terrain page: SP256.PAL applied (LoadPaletteBlock, not R:1DC4:047D),
 * then DAC 253 the fixed grey (61, 61, 61) */
void pdos_recipe_terrain_page(PdosDac *d, const PdosPic *sp256_pal);
/* R:0238:1BEB (VGA, the play screen): SP256.PAL (all 256 entries as the chunk holds them) with
 * entries 128..255 taken from back<g><a|m>.pal; `out` is the fade target of R:0238:1C86 */
void pdos_recipe_play(PdosDac *out, const PdosPic *sp256_pal, const PdosPic *back_pal);
/* O6:22CA..22E4 and O9:1228..1242: `base` (back<g><a|m>.pal, SLAM1.PAL) with entries 64..143 (bytes
 * C0h..1AFh of the triples) taken from king<NN>.pal (the leader screens, the O9 scene) */
void pdos_recipe_king(PdosDac *out, const PdosPic *base_pal, const PdosPic *king_pal);
/* R:0ADE:1584 (part), medium confidence: the discovery scene's palette: iconpg1.pal with its first
 * 85 entries taken from the discovr palette; the fade target of 30 steps */
void pdos_recipe_discovery(PdosDac *out, const PdosPic *iconpg1_pal, const PdosPic *discovr_pal);

/* ---- 5.3 fades ---------------------------------------------------------------------------------- */
/* R:0000:05B7: every component of all 256 entries is round((start * (65535 - w) + target * w) /
 * 65536): the products added in 32 bits, the low word's top bit added to the high word (shl bp, 1;
 * adc bx, 0).  `out` may be `start`.  w is the weight of area C's weight clock. */
void pdos_fade_step(PdosDac *out, const PdosDac *start, const PdosDac *target, uint16_t w);

/* ---- 5.3 cycling slots -------------------------------------------------------------------------- */
typedef struct PdosCycle {
    uint8_t lo, count;              /* DAC lo; count = min(hi - lo + 1, 16) (R:0000:0382); 0: unset */
    int8_t dir;                     /* +1 / -1: the step of the last R:0000:03FA (+3 / -3 bytes) */
    uint8_t pos;                    /* entry position in 0..count - 1 (the record's word / 3) */
    uint8_t colours[32][3];         /* the captured entries, then a copy without the last */
} PdosCycle;
/* R:0000:0382: count = min(hi - lo + 1, 16) entries read from the DAC now, a copy of them minus the
 * last appended, position 0.  hi <= lo (the listing's unsigned compare): nothing is changed and 0 is
 * returned.  The rate, the countdown and running are area C's. */
int pdos_cycle_setup(PdosCycle *c, const PdosDac *d, int lo, int hi);
/* R:0000:044A, one step: the position moves by one entry (dir > 0: down, wrapping at 0 to count - 1,
 * so each entry takes its lower neighbour's colour; dir < 0: up, wrapping to 0) and the count
 * entries from the doubled copy at that position are written to DAC lo...  An unset slot does
 * nothing. */
void pdos_cycle_step(PdosCycle *c, PdosDac *d, int dir);
/* n steps as n mod count (C.5.4); the DAC is written once when n > 0, so the result equals n single
 * steps; n = 0 writes nothing */
void pdos_cycle_advance(PdosCycle *c, PdosDac *d, int dir, uint32_t n);

/* ---- 5.5 the play palette ----------------------------------------------------------------------- */
#define PDOS_PLAY_SLOTS 3
typedef struct PdosPlay {
    PdosCycle slot[PDOS_PLAY_SLOTS];  /* R:1DC4:05DD: 96..103, 104..111, 112..127, direction + */
    uint8_t rgb8[768];                /* the DAC of the play palette through pdos_v8 */
    uint32_t dac_gen;                 /* the DAC's gen when rgb8 was converted; ~0u: never */
    uint32_t gen;                     /* bumped when rgb8 changed (the consumers reconvert) */
} PdosPlay;
void pdos_play_reset(PdosPlay *p);
/* R:1DC4:05DD: slots 1..3 set up from the DAC's colours now (rate 15 is C's/the probe's) */
void pdos_play_slots_setup(PdosPlay *p, const PdosDac *d);
/* WdwMapOpen 1208:0AF1 exit (5.5 item 1; R:01A8:0867 and R:01A8:086F): SP257.PIC's palette applied,
 * then the three slots set up from it */
void pdos_play_first(PdosPlay *p, PdosDac *d, const PdosPic *sp257);
/* the return from a full-screen scene (R:0238:1BEB): the recipe palette becomes the DAC; the slots
 * keep their captured colours and positions and run on, direction + (R:1DC4:0626 through R:0000:03FA,
 * no capture; extension D6e, the D6c review's R3); slots never set up are set up from the new DAC */
void pdos_play_back(PdosPlay *p, PdosDac *d, const PdosPic *sp256_pal, const PdosPic *back_pal);
/* each core CyclePaletteColors probe (1208:22B7; T7): every slot steps once, dir + */
void pdos_play_cycle(PdosPlay *p, PdosDac *d);
/* the 768-byte table (and the generation number) D's layer converts through; reconverted when the
 * DAC changed */
const uint8_t *pdos_play_rgb8(PdosPlay *p, const PdosDac *d, uint32_t *gen);

#endif /* PDOS_PAL_H */
