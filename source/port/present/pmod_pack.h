/*
 * pmod_pack.h - MODERN-44 (audit F9): the pack's file reads for a caller that decodes a picture itself (the startup
 * screens' art, pmst_assets.c, on the pool) and the prewarm's test accessor.  The pack itself: pmod.h, pmod_int.h.
 * Portable C.
 */
#ifndef CIV_PMOD_PACK_H
#define CIV_PMOD_PACK_H

#include <stddef.h>
#include <stdint.h>

/* file fi's bytes (host_alloc; the caller frees): 0, or -1 with a sentence in err and no note (a file already found
 * bad gives -1 at once).  The core's thread only (the pack's reader is one; under its lock while bands run) */
int pmod_file_read(int32_t fi, uint8_t **data, size_t *len, char *err, size_t en);
/* file fi could not be read or decoded (err): noted as pmod_img_get notes it ("file <name>", "  skipped: <err>"),
 * the file bad from then on; nothing when it was bad already */
void pmod_file_fail(int32_t fi, const char *err);
/* tests: the file of the prewarm's job i (pmod_prewarm_test_inline's jobs, in their order), -1 beyond them */
int32_t pmod_prewarm_test_file(int32_t i);

#endif /* CIV_PMOD_PACK_H */
