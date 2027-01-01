/*
 * pdos_pic.c - DOS pictures and palettes (pdos_pic.h; design ext-d1-draft-E.md E.6).
 *
 * The DOS reader takes little-endian words from a 512-byte buffer that a refill past the end of the
 * file leaves stale (FORMATS 1.3 item 1); here every header and chunk word must lie wholly inside
 * the file, and only the code stream's last word may be half (an odd-sized file): it reads as that
 * byte and 0, and a code using a bit of the missing byte is refused.  The LZW decoder is the DOS
 * routine R:0000:1318 on fixed arrays; RLE R:0000:12BC; rows R:1FA1:01A2.  Stale DOS state (the
 * previous code [68F8] across pictures, an entry made from it) is refused instead of modelled, so a
 * picture decodes the same in any order (E.6.2 "Refusals").
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_pic.h"

#define TAG_M0 0x304Du
#define TAG_E0 0x3045u
#define LZW_TABLE 2048u
#define LZW_MAX_BITS 11u          /* R:0000:125F clamps the width byte */
#define NO_PREFIX 0xFFFFu

typedef struct Rd {
    const uint8_t *p;
    uint32_t n, pos;
} Rd;

/* a word wholly inside the file */
static int word(Rd *r, uint16_t *v)
{
    if (r->pos > r->n || r->n - r->pos < 2u) {
        return PDOS_D_TRUNC;
    }
    *v = pdos_le16(r->p + r->pos);
    r->pos += 2u;
    return PDOS_D_OK;
}

typedef struct Lzw {
    Rd *rd;
    uint32_t bitpos;          /* the next code's first bit, counted from the file's start */
    uint32_t file_bits;       /* 8 * n */
    uint16_t bitbuf;          /* [68F4]: the last word read */
    uint32_t nbits;           /* [68F6]: its unused high bits */
    uint32_t cw, mask, next;  /* code width, mask, next entry */
    uint32_t maxw;            /* [68EF] */
    uint32_t prev;            /* [68F8] */
    uint8_t fc;               /* [68FA] */
    int first;                /* the next code is the first after a start or a reset */
    int stale100;             /* entry 100h was made from a code of the previous dictionary */
    uint32_t sp;              /* output stack depth */
    uint8_t rle_count, rle_last;   /* [68EC], [68ED] */
    uint16_t prefix[LZW_TABLE];
    uint8_t suffix[LZW_TABLE];
    uint8_t stack[LZW_TABLE + 1u];
} Lzw;

static void lzw_reset(Lzw *z)                  /* R:0000:1270 */
{
    uint32_t i;
    z->cw = 9u;
    z->mask = 0x1FFu;
    z->next = 0x100u;
    for (i = 0u; i < LZW_TABLE; i++) {
        z->prefix[i] = NO_PREFIX;
    }
    for (i = 0u; i < 256u; i++) {
        z->suffix[i] = (uint8_t)i;
    }
    z->first = 1;
    z->stale100 = 0;
}

/* R:0000:1318: one byte of the LZW stage */
static int lzw_byte(Lzw *z, uint8_t *out)
{
    uint32_t bx, cl, code, cur, ax, chain;
    if (z->sp > 0u) {
        *out = z->stack[--z->sp];
        return PDOS_D_OK;
    }
    bx = z->nbits != 0u ? (uint32_t)(z->bitbuf >> (16u - z->nbits)) : 0u;
    cl = z->nbits;
    if (cl < z->cw) {                          /* one word at most: cl < cw <= 11 */
        uint16_t w;
        if (z->rd->pos >= z->rd->n) {
            return PDOS_D_TRUNC;               /* a word wholly past the end */
        }
        if (z->rd->n - z->rd->pos == 1u) {     /* the half last word of an odd-sized file */
            w = z->rd->p[z->rd->pos];
        } else {
            w = pdos_le16(z->rd->p + z->rd->pos);
        }
        z->rd->pos += 2u;
        z->bitbuf = w;
        bx = (bx | ((uint32_t)w << cl)) & 0xFFFFu;
        cl += 16u;
    }
    if (z->bitpos + z->cw > z->file_bits) {
        return PDOS_D_LZW;                     /* a code using the missing byte */
    }
    z->bitpos += z->cw;
    z->nbits = cl - z->cw;
    code = bx & z->mask;
    cur = code;
    if (code >= z->next) {                     /* R:0000:1369..136D: KwKwK, and c > next as next */
        if (z->first) {
            return PDOS_D_LZW;                 /* the first code after a start or reset: no root */
        }
        cur = z->next;
        z->stack[z->sp++] = z->fc;
        ax = z->prev;
    } else {
        ax = code;
    }
    chain = 0u;
    for (;;) {
        if (ax == 0x100u && z->stale100) {
            return PDOS_D_LZW;                 /* an expansion through the stale entry 100h */
        }
        if (z->prefix[ax] == NO_PREFIX) {
            break;
        }
        if (++chain > LZW_TABLE || z->sp >= LZW_TABLE) {
            return PDOS_D_LZW;                 /* defence: chains strictly decrease */
        }
        z->stack[z->sp++] = z->suffix[ax];
        ax = z->prefix[ax];
    }
    z->fc = z->suffix[ax];
    z->stack[z->sp++] = z->fc;
    if (z->next >= LZW_TABLE) {
        return PDOS_D_LZW;                     /* cannot happen: the width is at most 11 */
    }
    z->suffix[z->next] = z->fc;
    if (z->first) {
        z->prefix[z->next] = 0u;               /* DOS: [68F8], a code of an earlier dictionary */
        if (z->next == 0x100u) {
            z->stale100 = 1;
        }
    } else {
        z->prefix[z->next] = (uint16_t)z->prev;
    }
    z->first = 0;
    z->next++;
    if (z->next > z->mask) {
        z->cw++;
        z->mask = z->mask * 2u + 1u;
    }
    if (z->cw > z->maxw) {
        lzw_reset(z);                          /* [68F8] keeps the old code */
    }
    z->prev = cur;
    *out = z->stack[--z->sp];
    return PDOS_D_OK;
}

/* R:0000:12BC..12EB: one byte of the RLE stage */
static int rle_byte(Lzw *z, uint8_t *out)
{
    uint8_t b, c;
    int r;
    if (z->rle_count != 0u) {
        z->rle_count = (uint8_t)(z->rle_count - 1u);
        *out = z->rle_last;
        return PDOS_D_OK;
    }
    if ((r = lzw_byte(z, &b)) != PDOS_D_OK) {
        return r;
    }
    if (b != 0x90u) {
        z->rle_last = b;
        *out = b;
        return PDOS_D_OK;
    }
    if ((r = lzw_byte(z, &c)) != PDOS_D_OK) {
        return r;
    }
    if (c == 0u) {
        z->rle_last = 0x90u;
        *out = 0x90u;
        return PDOS_D_OK;
    }
    z->rle_count = (uint8_t)(c - 2u);          /* n - 1, decremented now; n = 1 wraps to FFh */
    *out = z->rle_last;
    return PDOS_D_OK;
}

int pdos_pic_decode(const uint8_t *p, uint32_t n, PdosPic *out, uint8_t *px_buf)
{
    Rd rd;
    Lzw z;
    uint16_t tag, len, w, h, start;
    uint32_t y, x, rowbytes;
    int r;
    memset(out, 0, sizeof *out);
    rd.p = p;
    rd.n = n;
    rd.pos = 0u;
    for (;;) {                                 /* R:0000:109E..1135 */
        uint32_t words;
        if ((r = word(&rd, &tag)) != PDOS_D_OK) {
            return r;                          /* no X tag before the end */
        }
        if ((tag & 0xFFu) == 0x58u) {
            out->x1 = (uint8_t)((tag >> 8) & 1u);
            break;
        }
        if ((r = word(&rd, &len)) != PDOS_D_OK) {
            return r;
        }
        if (len > PDOS_PIC_MAX_CHUNK) {
            return PDOS_D_CHUNK;
        }
        words = (uint32_t)len >> 1;
        if (rd.n - rd.pos < 2u * words) {
            return PDOS_D_TRUNC;
        }
        if (tag == TAG_M0) {
            uint32_t blen = 2u * words, first, last;
            if (out->has_m0 || len > PDOS_PIC_MAX_M0 || blen < 2u) {
                return PDOS_D_CHUNK;
            }
            first = p[rd.pos];
            last = p[rd.pos + 1u];
            if (last < first || blen < 2u + 3u * (last - first + 1u)) {
                return PDOS_D_CHUNK;
            }
            out->has_m0 = 1u;
            out->m0_first = (uint8_t)first;
            out->m0_last = (uint8_t)last;
            memcpy(out->m0, p + rd.pos + 2u, blen - 2u);
        } else if (tag == TAG_E0) {
            uint32_t blen = 2u * words, first, last;
            if (out->has_e0) {
                out->e0_bad = 1u;              /* DOS would apply both in turn */
            } else if (len != 0u) {            /* E:0000:0506: a length word of 0 sets the flag alone */
                first = blen >= 2u ? p[rd.pos] : 0u;
                last = blen >= 2u ? p[rd.pos + 1u] : 0u;
                if (blen < 2u || last < first || blen < 2u + (last - first + 1u)) {
                    out->e0_bad = 1u;
                } else {
                    out->e0_first = (uint8_t)first;
                    out->e0_last = (uint8_t)last;
                    out->e0_n = (uint16_t)(last - first + 1u);
                    memcpy(out->e0, p + rd.pos + 2u, out->e0_n);
                }
            }
            out->has_e0 = 1u;
        }
        rd.pos += 2u * words;                  /* other chunks are skipped */
    }
    if ((r = word(&rd, &len)) != PDOS_D_OK || (r = word(&rd, &w)) != PDOS_D_OK ||
        (r = word(&rd, &h)) != PDOS_D_OK) {
        return r;                              /* R:0000:1138..119F: length (unused), w, h */
    }
    if (w == 0u && h == 0u) {
        return PDOS_D_OK;                      /* a palette */
    }
    if (w == 0u || h == 0u || w > PDOS_PIC_MAX_W || h > PDOS_PIC_MAX_H) {
        return PDOS_D_SIZE;
    }
    if ((r = word(&rd, &start)) != PDOS_D_OK) {
        return r;                              /* R:0000:1227..12A5 */
    }
    memset(&z, 0, sizeof z);
    z.rd = &rd;
    z.maxw = (start & 0xFFu) < LZW_MAX_BITS ? (start & 0xFFu) : LZW_MAX_BITS;
    z.bitbuf = start;
    z.nbits = 8u;
    z.bitpos = 8u * (rd.pos - 2u) + 8u;
    z.file_bits = 8u * n;
    lzw_reset(&z);
    rowbytes = out->x1 ? ((uint32_t)w + 1u) / 2u : w;
    for (y = 0u; y < h; y++) {                 /* R:1FA1:01A2 per row; the states run on */
        uint8_t *row = px_buf + y * (uint32_t)w;
        for (x = 0u; x < rowbytes; x++) {
            uint8_t v;
            if ((r = rle_byte(&z, &v)) != PDOS_D_OK) {
                return r;
            }
            if (out->x1) {
                row[2u * x] = (uint8_t)(v & 0x0Fu);
                if (2u * x + 1u < w) {
                    row[2u * x + 1u] = (uint8_t)(v >> 4);
                }
            } else {
                row[x] = v;
            }
        }
    }
    out->w = w;
    out->h = h;
    out->px = px_buf;
    return PDOS_D_OK;
}

void pdos_pal_dac(const PdosPic *p, uint8_t rgb6[768])
{
    uint32_t i, k;
    if (p == NULL || !p->has_m0) {
        return;
    }
    for (i = p->m0_first, k = 0u; i <= p->m0_last; i++, k++) {
        rgb6[3u * i] = p->m0[3u * k];
        rgb6[3u * i + 1u] = p->m0[3u * k + 1u];
        rgb6[3u * i + 2u] = p->m0[3u * k + 2u];
    }
}
