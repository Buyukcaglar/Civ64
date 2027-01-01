/*
 * pdos_charmap.c - the Windows-1252 fold (pdos_charmap.h; extension D4a; ext-d1-draft-B.md 10.4,
 * Choice B13).  The rows are the design's table; the Windows-1252 knowledge is the port's own
 * (recorded in DESIGN and FIDELITY as a port choice).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_charmap.h"

/* the replacement of every byte of 80h..FFh (index b - 80h); anything not named is "?" */
static const char *const high[128] = {
    /* 80 */ "?",   "?",   "'",   "?",   "\"",  "...", "?",   "?",
    /* 88 */ "?",   "?",   "S",   "?",   "OE",  "?",   "Z",   "?",
    /* 90 */ "?",   "'",   "'",   "\"",  "\"",  "?",   "-",   "-",
    /* 98 */ "?",   "TM",  "s",   "?",   "oe",  "?",   "z",   "Y",
    /* A0 */ " ",   "!",   "?",   "?",   "?",   "?",   "?",   "?",
    /* A8 */ "?",   "(C)", "?",   "\"",  "?",   "?",   "(R)", "?",
    /* B0 */ "?",   "?",   "?",   "?",   "?",   "?",   "?",   "?",
    /* B8 */ "?",   "?",   "?",   "\"",  "?",   "?",   "?",   "?",
    /* C0 */ "A",   "A",   "A",   "A",   "A",   "A",   "AE",  "C",
    /* C8 */ "E",   "E",   "E",   "E",   "I",   "I",   "I",   "I",
    /* D0 */ "D",   "N",   "O",   "O",   "O",   "O",   "O",   "x",
    /* D8 */ "O",   "U",   "U",   "U",   "U",   "Y",   "Th",  "ss",
    /* E0 */ "a",   "a",   "a",   "a",   "a",   "a",   "ae",  "c",
    /* E8 */ "e",   "e",   "e",   "e",   "i",   "i",   "i",   "i",
    /* F0 */ "d",   "n",   "o",   "o",   "o",   "o",   "o",   "/",
    /* F8 */ "o",   "u",   "u",   "u",   "u",   "y",   "th",  "y"};

/* A1 is the inverted exclamation mark and BF the inverted question mark (rows "A1h, BFh"): the
 * table above has "!" at A1; BF is the last of the B8 row */
const char *pdos_fold_byte(uint8_t b)
{
    static char one[256][2];
    if (b >= 0x20u && b <= 0x7Eu) {
        one[b][0] = (char)b;
        one[b][1] = '\0';
        return one[b];
    }
    if (b == 0x09u) {
        return " ";
    }
    if (b == 0xBFu) {
        return "?";
    }
    if (b >= 0x80u) {
        return high[b - 0x80u];
    }
    return "?";
}

size_t pdos_fold(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    size_t i;
    size_t w = 0u;
    if (cap == 0u) {
        return 0u;
    }
    for (i = 0u; i < n; i++) {
        const char *r = pdos_fold_byte(in[i]);
        size_t len = strlen(r);
        if (w + len + 1u > cap) {
            break;
        }
        memcpy(out + w, r, len);
        w += len;
    }
    out[w] = 0u;
    return w;
}
