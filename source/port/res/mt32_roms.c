/*
 * mt32_roms.c - the Roland MT-32's ROMs (mt32_roms.h; OPT-AUDIO-MT32-03/05; docs/dos-audio-mt32-record.md 3).
 * No stdio; messages are built with string.h only, as zip.c's.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "mt32_roms.h"
#include "sha256.h"
#include "zip.h"

/* err := the concatenation of the strings of `parts` (a NULL ends them), cut to n - 1 characters */
static void say(char *err, size_t n, const char *const *parts)
{
    size_t k = 0u;
    if (n == 0u) {
        return;
    }
    for (; *parts != NULL; parts++) {
        size_t m = strlen(*parts);
        if (m > n - 1u - k) {
            m = n - 1u - k;
        }
        memcpy(err + k, *parts, m);
        k += m;
    }
    err[k] = '\0';
}

/* v in decimal into d (at least 11 bytes) */
static const char *dec(uint32_t v, char *d)
{
    char t[11];
    size_t k = 0u, i;
    do {
        t[k++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0u);
    for (i = 0u; i < k; i++) {
        d[i] = t[k - 1u - i];
    }
    d[k] = '\0';
    return d;
}

/* the entry `name` of z, of `size` bytes and SHA-256 `sha`, into a host_alloc'd buffer: NULL with err */
static uint8_t *rom(const ZipArchive *z, const char *name, uint32_t size, const char *sha, char *err, size_t n)
{
    char zerr[160];
    char hex[65];
    char a[11], b[11];
    uint8_t *buf;
    int i = zip_find_base(z, name, NULL);
    if (i < 0) {
        const char *const m[] = {MT32_ROMS_ZIP, i == -1 ? " does not hold " : " holds more than one ", name, ".",
                                 NULL};
        say(err, n, m);
        return NULL;
    }
    if (z->entries[i].usize != size) {
        const char *const m[] = {name, " in ", MT32_ROMS_ZIP, " is not the pinned ROM (",
                                 dec(z->entries[i].usize, a), " bytes, not ", dec(size, b), ").", NULL};
        say(err, n, m);
        return NULL;
    }
    buf = (uint8_t *)host_alloc(size);
    if (zip_extract(z, (uint32_t)i, buf, zerr, sizeof zerr) != 0) {
        const char *const m[] = {name, " in ", MT32_ROMS_ZIP, " cannot be read: ", zerr, NULL};
        say(err, n, m);
        host_free(buf);
        return NULL;
    }
    sha256_hex(buf, size, hex);
    if (memcmp(hex, sha, 64u) != 0) {
        const char *const m[] = {name, " in ", MT32_ROMS_ZIP, " is not the pinned ROM (a different SHA-256).", NULL};
        say(err, n, m);
        host_free(buf);
        return NULL;
    }
    return buf;
}

int mt32_roms_load(const uint8_t *zip, uint32_t size, Mt32Roms *r, char *err, size_t n)
{
    ZipArchive z;
    char zerr[160];
    r->control = NULL;
    r->pcm = NULL;
    if (zip == NULL || zip_open(&z, zip, size, zerr, sizeof zerr) != 0) {
        const char *const m[] = {MT32_ROMS_ZIP, " is not a valid ZIP file: ", zip == NULL ? "no bytes." : zerr, NULL};
        say(err, n, m);
        return -1;
    }
    r->control = rom(&z, MT32_ROMS_CONTROL, MT32_ROMS_CONTROL_SIZE, MT32_ROMS_CONTROL_SHA256, err, n);
    if (r->control != NULL) {
        r->pcm = rom(&z, MT32_ROMS_PCM, MT32_ROMS_PCM_SIZE, MT32_ROMS_PCM_SHA256, err, n);
    }
    zip_close(&z);
    if (r->pcm == NULL) {
        mt32_roms_free(r);
        return -1;
    }
    return 0;
}

void mt32_roms_free(Mt32Roms *r)
{
    if (r->control != NULL) {
        host_free(r->control);
    }
    if (r->pcm != NULL) {
        host_free(r->pcm);
    }
    r->control = NULL;
    r->pcm = NULL;
}
