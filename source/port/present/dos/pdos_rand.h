/*
 * pdos_rand.h - the presentation-local DOS generator (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 9.3; DOS-PROFILE 0.6 rule 2).  For DOS-only effects with no core
 * decision (the newspaper's torn edge, the ornamental border's tile choice): the C run time's
 * srand/rand (R:2045:2AD8, R:2045:2AEA) and the program's random(n) (R:1DC4:005D).  Never the core's
 * g_randSeed and never a clock.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_RAND_H
#define PDOS_RAND_H

#include <stdint.h>

typedef struct PdosRand {
    uint32_t s;               /* DGROUP:5C38 (low word) and 5C3A (high word) */
} PdosRand;

/* R:2045:2AD8..2AE8: srand takes a 16-bit seed: the low word is the seed, the high word 0 */
void pdos_srand(PdosRand *r, uint16_t seed);
/* R:2045:2AEA..2B11: s = s * 000343FDh + 00269EC3h (32 bits); the result is (s >> 16) & 7FFFh */
uint16_t pdos_rand(PdosRand *r);
/* R:1DC4:005D..007B: n and rand() sign-extended, their 32-bit product (R:2045:31DE), shifted right
 * arithmetically by 15 (R:2045:32C0: sar/rcr), the low word.  For n > 0: 0 .. n - 1 */
int16_t pdos_random(PdosRand *r, int16_t n);

/* Choice B11: the seed of the effect instance `ordinal` of the named effect: FNV-1a-32 of the
 * name's bytes then of the ordinal's four bytes (little-endian), folded to the 16 bits of
 * srand (h ^ (h >> 16), low word).  Never g_randSeed, never time. */
uint16_t pdos_effect_seed(const char *effect, uint32_t ordinal);

/* the calls of pdos_srand and pdos_rand so far (pdos_random counts through pdos_rand); a test reads it
 * before and after a program that must not use the generator (ext-d1-draft-C.md C.15.1 item 7: the
 * intro and Birth programs).  Never read by the presentation. */
uint32_t pdos_rand_calls(void);

#endif /* PDOS_RAND_H */
