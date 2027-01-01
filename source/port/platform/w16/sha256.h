/*
 * sha256.h - SHA-256 (FIPS 180-4) for the data-directory check of start-up: civ64 runs only
 * with the pinned civ.exe (x64-port-prompt.md 4 item 2), and the NE loader parses only a file
 * that passed this check (review finding m10).  Portable C.
 */
#ifndef CIV_SHA256_H
#define CIV_SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct Sha256 {
    uint32_t h[8];
    uint8_t block[64];
    uint32_t fill;            /* bytes in block */
    uint32_t len_lo, len_hi;  /* message length in bytes (64-bit) */
} Sha256;

void sha256_init(Sha256 *c);
void sha256_update(Sha256 *c, const uint8_t *data, size_t n);
void sha256_final(Sha256 *c, uint8_t out[32]);
/* the digest of data as 64 lower-case hex characters plus NUL */
void sha256_hex(const uint8_t *data, size_t n, char out[65]);

/* the pinned original civ.exe (x64-port-prompt.md 1) */
#define CIV_EXE_SIZE 832512u
#define CIV_EXE_SHA256 "a66ec64020f10adb81613964f3d08a11ea278b6a5a060c8e49d1ea1fd3ba1788"

#endif /* CIV_SHA256_H */
