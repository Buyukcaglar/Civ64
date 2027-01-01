/*
 * pdos_charmap.h - the Windows-1252 fold of core text to DOS-drawable bytes (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 10.4, Choice B13).  The DOS program has no substitution of its own
 * (DOS-PROFILE 0.6 rule 8): this is a port choice.  Core (dynamic) text goes through the fold
 * before it is measured, wrapped, truncated or drawn; DOS static text is drawn raw.  Every output
 * byte is in 20h..7Eh, so core text never carries a colour byte of G#21 (10.2).  Portable C.
 */
#ifndef PDOS_CHARMAP_H
#define PDOS_CHARMAP_H

#include <stddef.h>
#include <stdint.h>

/* What byte b becomes: a NUL-terminated string of one to three bytes in 20h..7Eh. */
const char *pdos_fold_byte(uint8_t b);

/* Folds in[0..n) into out (NUL-terminated, at most cap - 1 bytes of text; the rest is cut): the
 * number of bytes written before the NUL.  cap 0 writes nothing. */
size_t pdos_fold(const uint8_t *in, size_t n, uint8_t *out, size_t cap);

#endif /* PDOS_CHARMAP_H */
