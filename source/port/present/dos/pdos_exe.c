/*
 * pdos_exe.c - the DOS program image (pdos_exe.h; design ext-d1-draft-E.md E.5).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_exe.h"

int pdos_mz_parse(const uint8_t *p, uint32_t n, uint32_t base, PdosMz *out)
{
    const uint8_t *h;
    uint32_t cblp, cp, end, hdr;
    memset(out, 0, sizeof *out);
    if (base > n || n - base < 28u) {
        return PDOS_D_TRUNC;
    }
    h = p + base;
    if (!((h[0] == 'M' && h[1] == 'Z') || (h[0] == 'Z' && h[1] == 'M'))) {
        return PDOS_D_MZ;
    }
    cblp = pdos_le16(h + 2);
    cp = pdos_le16(h + 4);
    if (cblp >= 512u || cp < 1u) {
        return PDOS_D_MZ;
    }
    end = cp * 512u - (cblp != 0u ? 512u - cblp : 0u);
    hdr = (uint32_t)pdos_le16(h + 8) * 16u;
    if (hdr > end || end > n - base) {
        return PDOS_D_MZ;
    }
    out->nrel = pdos_le16(h + 6);
    out->lfarlc = pdos_le16(h + 24);
    if (out->nrel != 0u && (uint32_t)out->lfarlc + 4u * out->nrel > hdr) {
        return PDOS_D_MZ;   /* the relocation table lies inside the header */
    }
    out->base = base;
    out->header = hdr;
    out->image_end = end;
    out->ss = pdos_le16(h + 14);
    out->sp = pdos_le16(h + 16);
    out->ip = pdos_le16(h + 20);
    out->cs = pdos_le16(h + 22);
    out->ovl = pdos_le16(h + 26);
    return PDOS_D_OK;
}

void pdos_root_free(PdosRoot *r)
{
    host_free(r->image);
    host_free(r->pairs);
    host_free(r->sorted);
    memset(r, 0, sizeof *r);
}

/* the linear addresses of the pairs, sorted ascending (Shell sort: no recursion) */
static void sort_relocations(PdosRoot *r)
{
    uint32_t i, gap;
    r->sorted = (uint32_t *)host_alloc((size_t)(r->nreloc != 0u ? r->nreloc : 1u) * sizeof(uint32_t));
    for (i = 0u; i < r->nreloc; i++) {
        r->sorted[i] = (uint32_t)r->pairs[2u * i + 1u] * 16u + r->pairs[2u * i];
    }
    for (gap = r->nreloc / 2u; gap > 0u; gap /= 2u) {
        for (i = gap; i < r->nreloc; i++) {
            uint32_t v = r->sorted[i];
            uint32_t j = i;
            while (j >= gap && r->sorted[j - gap] > v) {
                r->sorted[j] = r->sorted[j - gap];
                j -= gap;
            }
            r->sorted[j] = v;
        }
    }
}

int pdos_root_is_reloc(const PdosRoot *r, uint32_t linear)
{
    uint32_t lo = 0u, hi = r->nreloc;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (r->sorted[mid] == linear) {
            return 1;
        }
        if (r->sorted[mid] < linear) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return 0;
}

/* E.5.2 step 4: the backward command loop on dst, in place.  s and d are the read and write
 * cursors; the unread packed bytes dst[0..s] are never overwritten. */
static int unpack(uint8_t *dst, uint32_t h, uint32_t dsize, uint32_t *commands)
{
    int32_t s = (int32_t)h - 1;
    int32_t d = (int32_t)dsize - 1;
    uint32_t max = h / 3u + 1u;
    uint32_t n = 0u;
    while (s >= 0 && dst[s] == 0xFFu) {
        s--;
    }
    for (;;) {
        uint8_t cmd;
        int32_t count;
        if (n >= max || s < 2) {
            return PDOS_D_EXEPACK;
        }
        cmd = dst[s];
        count = (int32_t)((uint32_t)dst[s - 1] << 8 | dst[s - 2]);
        s -= 3;
        if ((cmd & 0xFEu) == 0xB0u) {
            uint8_t value;
            if (s < 0) {
                return PDOS_D_EXEPACK;
            }
            value = dst[s];
            s--;
            if (count > d + 1 || d - count < s) {
                return PDOS_D_EXEPACK;
            }
            memset(dst + (d - count + 1), value, (size_t)count);
            d -= count;
        } else if ((cmd & 0xFEu) == 0xB2u) {
            if (count > s + 1 || count > d + 1 || d < s) {
                return PDOS_D_EXEPACK;
            }
            memmove(dst + (d - count + 1), dst + (s - count + 1), (size_t)count);
            d -= count;
            s -= count;
        } else {
            return PDOS_D_EXEPACK;
        }
        n++;
        if ((cmd & 1u) != 0u) {
            break;
        }
    }
    *commands = n;
    return PDOS_D_OK;
}

#define EXEPACK_RELOCS 293u   /* 16-byte header + 255 bytes of stub code + the 22-byte message (E.5.2) */

int pdos_exepack(const uint8_t *exe, uint32_t n, PdosRoot *out)
{
    PdosMz mz;
    const uint8_t *lm, *x;
    uint32_t L, H, D, p, g, count;
    int r;
    memset(out, 0, sizeof *out);
    r = pdos_mz_parse(exe, n, 0u, &mz);
    if (r != PDOS_D_OK) {
        return r;
    }
    if (mz.nrel != 0u) {
        return PDOS_D_EXEPACK;          /* an EXEPACK root has no header relocations */
    }
    lm = exe + mz.header;
    L = mz.image_end - mz.header;
    H = (uint32_t)mz.cs * 16u;
    if (H < 3u || H > L || L - H < 16u || mz.ip != 0x10u) {
        return PDOS_D_EXEPACK;
    }
    x = lm + H;
    if (pdos_le16(x + 14) != 0x4252u || pdos_le16(x + 6) != L - H) {   /* "RB"; exepack_size */
        return PDOS_D_EXEPACK;
    }
    D = (uint32_t)pdos_le16(x + 12) * 16u;
    if (D < H || D > PDOS_ROOT_MAX) {
        return PDOS_D_EXEPACK;
    }
    /* step 5 first (no allocation yet): the packed relocations end exactly at L */
    p = H + EXEPACK_RELOCS;
    count = 0u;
    for (g = 0u; g < 16u; g++) {
        uint32_t k, c;
        if (p > L || L - p < 2u) {
            return PDOS_D_EXEPACK;
        }
        c = pdos_le16(lm + p);
        p += 2u;
        if ((L - p) / 2u < c) {
            return PDOS_D_EXEPACK;
        }
        for (k = 0u; k < c; k++) {
            uint32_t linear = g * 0x10000u + pdos_le16(lm + p + 2u * k);
            if (linear + 2u > D) {
                return PDOS_D_EXEPACK;
            }
        }
        p += 2u * c;
        count += c;
    }
    if (p != L) {
        return PDOS_D_EXEPACK;
    }
    out->image = (uint8_t *)host_alloc(D);
    out->size = D;
    memcpy(out->image, lm, H);
    r = unpack(out->image, H, D, &out->commands);
    if (r != PDOS_D_OK) {
        pdos_root_free(out);
        return r;
    }
    out->nreloc = count;
    out->pairs = (uint16_t *)host_alloc((size_t)(count != 0u ? count : 1u) * 4u);
    p = H + EXEPACK_RELOCS;
    count = 0u;
    for (g = 0u; g < 16u; g++) {
        uint32_t k, c = pdos_le16(lm + p);
        p += 2u;
        for (k = 0u; k < c; k++) {
            out->pairs[2u * count] = pdos_le16(lm + p);
            out->pairs[2u * count + 1u] = (uint16_t)(g * 0x1000u);
            p += 2u;
            count++;
        }
    }
    sort_relocations(out);
    out->ip = pdos_le16(x);
    out->cs = pdos_le16(x + 2);
    out->sp = pdos_le16(x + 8);
    out->ss = pdos_le16(x + 10);
    out->file_end = mz.image_end;
    return PDOS_D_OK;
}

int pdos_unpacked(const uint8_t *exe, uint32_t n, PdosRoot *out)
{
    PdosMz mz;
    uint32_t L, i;
    int r;
    memset(out, 0, sizeof *out);
    r = pdos_mz_parse(exe, n, 0u, &mz);
    if (r != PDOS_D_OK) {
        return r;
    }
    L = mz.image_end - mz.header;
    if (L > PDOS_ROOT_MAX) {
        return PDOS_D_MZ;
    }
    for (i = 0u; i < mz.nrel; i++) {
        const uint8_t *e = exe + mz.lfarlc + 4u * i;
        if ((uint32_t)pdos_le16(e + 2) * 16u + pdos_le16(e) + 2u > L) {
            return PDOS_D_MZ;
        }
    }
    out->image = (uint8_t *)host_alloc(L != 0u ? L : 1u);
    out->size = L;
    memcpy(out->image, exe + mz.header, L);
    out->nreloc = mz.nrel;
    out->pairs = (uint16_t *)host_alloc((size_t)(mz.nrel != 0u ? mz.nrel : 1u) * 4u);
    for (i = 0u; i < mz.nrel; i++) {
        const uint8_t *e = exe + mz.lfarlc + 4u * i;
        out->pairs[2u * i] = pdos_le16(e);
        out->pairs[2u * i + 1u] = pdos_le16(e + 2);
    }
    sort_relocations(out);
    out->cs = mz.cs;
    out->ip = mz.ip;
    out->ss = mz.ss;
    out->sp = mz.sp;
    out->file_end = mz.image_end;
    return PDOS_D_OK;
}

int pdos_overlays(const uint8_t *exe, uint32_t n, uint32_t start, PdosOverlay out[PDOS_OVERLAYS + 1])
{
    uint32_t p = start;
    int i;
    memset(out, 0, sizeof(PdosOverlay) * (PDOS_OVERLAYS + 1));
    for (i = 1; i <= PDOS_OVERLAYS; i++) {
        PdosMz mz;
        int r;
        while (p < n && exe[p] == 0u) {
            p++;
        }
        if (p >= n) {
            return PDOS_D_TRUNC;
        }
        r = pdos_mz_parse(exe, n, p, &mz);
        if (r != PDOS_D_OK) {
            return r;
        }
        if (mz.ovl != (uint16_t)i) {
            return PDOS_D_MZ;
        }
        out[i].base = p;
        out[i].lm = p + mz.header;
        out[i].size = mz.image_end - mz.header;
        out[i].number = mz.ovl;
        out[i].nrel = mz.nrel;
        p += mz.image_end;
    }
    return p == n ? PDOS_D_OK : PDOS_D_MZ;
}
