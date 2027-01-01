/*
 * zip.c - a read-only ZIP reader and a raw DEFLATE decoder (zip.h).  Portable C (base prompt 1):
 * no stdio; messages are built with string.h only.  Written for the port from APPNOTE.TXT and
 * RFC 1951 (canonical Huffman codes decoded by code-length counts).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "zip.h"

/* ---- messages ------------------------------------------------------------------------------- */
static void msg_cat(char *err, size_t n, const char *s)
{
    size_t l;
    if (err == NULL || n == 0u) {
        return;
    }
    l = strlen(err);
    while (*s != '\0' && l + 1u < n) {
        err[l++] = *s++;
    }
    err[l] = '\0';
}

static void msg_num(char *err, size_t n, uint32_t v)
{
    char d[11];
    int i = 10;
    d[10] = '\0';
    do {
        d[--i] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && i > 0);
    msg_cat(err, n, d + i);
}

static int fail(char *err, size_t n, const char *a, const char *name, const char *b)
{
    if (err != NULL && n > 0u) {
        err[0] = '\0';
        msg_cat(err, n, a);
        if (name != NULL) {
            msg_cat(err, n, name);
        }
        if (b != NULL) {
            msg_cat(err, n, b);
        }
    }
    return -1;
}

/* ---- CRC-32 --------------------------------------------------------------------------------- */
uint32_t zip_crc32(uint32_t crc, const uint8_t *p, size_t n)
{
    /* reflected polynomial 0xEDB88320, four bits at a time (no mutable state) */
    static const uint32_t t[16] = {0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
                                   0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
                                   0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
                                   0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    size_t i;
    crc = ~crc;
    for (i = 0u; i < n; i++) {
        crc ^= p[i];
        crc = (crc >> 4) ^ t[crc & 15u];
        crc = (crc >> 4) ^ t[crc & 15u];
    }
    return ~crc;
}

/* ---- raw DEFLATE (RFC 1951) ------------------------------------------------------------------ */
/* MODERN-03c (the user's rule of 2026-11-02, docs/modern-pack-format.md: no caps): positions are size_t, the input may
 * come in windows from a fill callback (zip_inflate_stream) and the output may go to a sink through a sliding window
 * of INF_WINDOW bytes, so an entry of any size inflates without its compressed or inflated bytes in memory at once. */
#define INF_HISTORY 32768u          /* RFC 1951's largest distance */
#define INF_WINDOW (2u * INF_HISTORY + 1024u)
typedef struct Inf {
    const uint8_t *in;
    size_t in_len;
    size_t in_pos;
    uint64_t in_done;               /* the input of the windows before this one */
    ZipFill fill;                   /* NULL: in[0..in_len) is all the input */
    void *fctx;
    uint32_t bitbuf;
    int bitcnt;
    uint8_t *out;
    size_t out_len;                 /* the buffer's size (the window's, with a sink) */
    size_t out_pos;
    ZipSink sink;                   /* NULL: out holds the whole output */
    void *sctx;
    uint64_t out_base;              /* with a sink: the bytes slid out of the window */
    uint64_t out_total;             /* with a sink: the output declared */
    size_t flushed;                 /* with a sink: out[0..flushed) went to the sink already */
    int eof;                        /* the input ran out */
} Inf;

/* the next input window: 1, or 0 when there is none (or no fill) */
static int more(Inf *s)
{
    if (s->fill == NULL) {
        return 0;
    }
    s->in_done += s->in_len;
    s->in_pos = 0u;
    if (s->fill(s->fctx, &s->in, &s->in_len) != 0 || s->in == NULL || s->in_len == 0u) {
        s->in_len = 0u;
        return 0;
    }
    return 1;
}

/* room for n more output bytes: 0, -2 (more output than declared) or -15 (the sink stopped) */
static int room(Inf *s, size_t n)
{
    if (s->sink == NULL) {
        return n > s->out_len - s->out_pos ? -2 : 0;
    }
    if (s->out_base + s->out_pos + n > s->out_total) {
        return -2;
    }
    if (s->out_pos + n > s->out_len) {
        /* slide: what is not yet flushed to the sink, then keep the last INF_HISTORY bytes (n <= 258 here, so
         * out_pos > INF_WINDOW - 258 >= INF_HISTORY) */
        if (s->out_pos > s->flushed && s->sink(s->sctx, s->out + s->flushed, s->out_pos - s->flushed) != 0) {
            return -15;
        }
        memmove(s->out, s->out + s->out_pos - INF_HISTORY, INF_HISTORY);
        s->out_base += s->out_pos - INF_HISTORY;
        s->out_pos = INF_HISTORY;
        s->flushed = INF_HISTORY;
    }
    return 0;
}

/* MODERN-15: an inflate of input all in memory (no fill) looks the codes of up to INF_FAST bits up by their first
 * bits (the Modern pack's PNGs: the Huffman codes read bit by bit took most of a 50 MB image's 1.5 s); it reads whole
 * bytes ahead into the bit buffer and gives them back where the input's position counts (inf_unread) */
#define INF_FAST 9
typedef struct Huff {
    int16_t count[16];              /* codes of each length */
    int16_t symbol[288];            /* symbols ordered by code */
    uint16_t fast[1u << INF_FAST];  /* by the next INF_FAST bits: length << 12 | symbol, 0 for a longer code or none */
} Huff;

/* the whole bytes read ahead into the bit buffer given back to the input */
static void inf_unread(Inf *s)
{
    s->in_pos -= (size_t)(s->bitcnt >> 3);
    s->bitcnt &= 7;
    s->bitbuf &= (1u << s->bitcnt) - 1u;
}

static uint32_t getbits(Inf *s, int need)
{
    uint32_t v = s->bitbuf;
    while (s->bitcnt < need) {
        if (s->in_pos >= s->in_len && !more(s)) {
            s->eof = 1;                          /* sticky: every caller fails on it */
            s->bitbuf = v;
            return 0u;
        }
        v |= (uint32_t)s->in[s->in_pos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = v >> need;
    s->bitcnt -= need;
    return v & ((1u << need) - 1u);
}

/* the next symbol of code h, or -1 (input exhausted or no code of 15 bits matches) */
static int decode(Inf *s, const Huff *h)
{
    int code = 0;
    int first = 0;
    int index = 0;
    int len;
    if (s->fill == NULL) {
        uint32_t e;
        while (s->bitcnt <= 24 && s->in_pos < s->in_len) {
            s->bitbuf |= (uint32_t)s->in[s->in_pos++] << s->bitcnt;    /* MODERN-15: ahead (inf_unread) */
            s->bitcnt += 8;
        }
        e = s->bitcnt >= INF_FAST ? h->fast[s->bitbuf & ((1u << INF_FAST) - 1u)] : 0u;
        if (e != 0u) {
            s->bitbuf >>= e >> 12;
            s->bitcnt -= (int)(e >> 12);
            return (int)(e & 0xFFFu);
        }
    }
    for (len = 1; len <= 15; len++) {
        int count;
        code |= (int)getbits(s, 1);
        if (s->eof) {
            return -1;
        }
        count = h->count[len];
        if (code - count < first) {
            return h->symbol[index + (code - first)];
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

/* builds h from n code lengths: < 0 over-subscribed, 0 complete, > 0 incomplete (codes left) */
static int construct(Huff *h, const int16_t *length, int n)
{
    int16_t offs[16];
    int len;
    int sym;
    int left = 1;
    memset(h->fast, 0, sizeof h->fast);
    for (len = 0; len <= 15; len++) {
        h->count[len] = 0;
    }
    for (sym = 0; sym < n; sym++) {
        h->count[length[sym]]++;
    }
    if (h->count[0] == n) {
        return 0;                                /* no codes: complete, but nothing decodes */
    }
    for (len = 1; len <= 15; len++) {
        left <<= 1;
        left -= h->count[len];
        if (left < 0) {
            return left;
        }
    }
    offs[1] = 0;
    for (len = 1; len < 15; len++) {
        offs[len + 1] = (int16_t)(offs[len] + h->count[len]);
    }
    for (sym = 0; sym < n; sym++) {
        if (length[sym] != 0) {
            h->symbol[offs[length[sym]]++] = (int16_t)sym;
        }
    }
    {
        /* MODERN-15: the canonical codes of up to INF_FAST bits, by their bits in the stream's order (reversed) */
        uint32_t code = 0u;
        int idx = 0;
        for (len = 1; len <= 15; len++) {
            int k;
            for (k = 0; k < h->count[len]; k++, idx++, code++) {
                uint32_t r = 0u;
                uint32_t c = code;
                uint32_t f;
                int b;
                if (len > INF_FAST) {
                    continue;
                }
                for (b = 0; b < len; b++) {
                    r = (r << 1) | (c & 1u);
                    c >>= 1;
                }
                for (f = r; f < (1u << INF_FAST); f += 1u << len) {
                    h->fast[f] = (uint16_t)((len << 12) | h->symbol[idx]);
                }
            }
            code <<= 1;
        }
    }
    return left;
}

static const uint16_t g_lbase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                     31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t g_lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                   2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t g_dbase[30] = {1,    2,    3,    4,    5,    7,     9,     13,    17,  25,
                                     33,   49,   65,   97,   129,  193,   257,   385,   513, 769,
                                     1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t g_dext[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                   6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

/* the data of one block coded with lencode/distcode, up to its end-of-block symbol */
static int codes(Inf *s, const Huff *lencode, const Huff *distcode)
{
    for (;;) {
        int sym = decode(s, lencode);
        if (sym < 0) {
            return -10;
        }
        if (sym < 256) {
            int e = room(s, 1u);
            if (e != 0) {
                return e;
            }
            s->out[s->out_pos++] = (uint8_t)sym;
        } else if (sym == 256) {
            return 0;
        } else {
            uint32_t len;
            uint32_t dist;
            sym -= 257;
            if (sym >= 29) {
                return -11;                      /* length codes 286, 287 */
            }
            len = g_lbase[sym] + getbits(s, g_lext[sym]);
            sym = decode(s, distcode);
            if (sym < 0) {
                return -10;
            }
            if (sym >= 30) {
                return -12;                      /* distance codes 30, 31 */
            }
            dist = g_dbase[sym] + getbits(s, g_dext[sym]);
            if (s->eof) {
                return -10;
            }
            if (dist > s->out_base + s->out_pos) {
                return -13;
            }
            {
                int e = room(s, len);
                if (e != 0) {
                    return e;
                }
            }
            while (len-- > 0u) {
                s->out[s->out_pos] = s->out[s->out_pos - dist];
                s->out_pos++;
            }
        }
    }
}

static int stored(Inf *s)
{
    uint8_t h[4];
    size_t len;
    int i;
    inf_unread(s);                               /* MODERN-15 */
    s->bitbuf = 0u;                              /* to the next byte boundary */
    s->bitcnt = 0;
    for (i = 0; i < 4; i++) {
        if (s->in_pos >= s->in_len && !more(s)) {
            return -10;
        }
        h[i] = s->in[s->in_pos++];
    }
    len = (size_t)h[0] | ((size_t)h[1] << 8);
    if (h[2] != (uint8_t)~h[0] || h[3] != (uint8_t)~h[1]) {
        return -3;
    }
    if (s->fill == NULL && s->in_len - s->in_pos < len) {
        return -10;
    }
    while (len > 0u) {
        size_t k;
        int e;
        if (s->in_pos >= s->in_len && !more(s)) {
            return -10;
        }
        k = s->in_len - s->in_pos;
        k = k < len ? k : len;
        k = s->sink != NULL && k > 256u ? 256u : k;   /* through the window in pieces room() can slide for */
        e = room(s, k);
        if (e != 0) {
            return e;
        }
        memcpy(s->out + s->out_pos, s->in + s->in_pos, k);
        s->in_pos += k;
        s->out_pos += k;
        len -= k;
    }
    return 0;
}

static int fixed(Inf *s)
{
    Huff lencode;                                /* built per block: no mutable static state */
    Huff distcode;
    int16_t lengths[288];
    int sym;
    for (sym = 0; sym < 144; sym++) {
        lengths[sym] = 8;
    }
    for (; sym < 256; sym++) {
        lengths[sym] = 9;
    }
    for (; sym < 280; sym++) {
        lengths[sym] = 7;
    }
    for (; sym < 288; sym++) {
        lengths[sym] = 8;
    }
    (void)construct(&lencode, lengths, 288);
    for (sym = 0; sym < 30; sym++) {
        lengths[sym] = 5;
    }
    (void)construct(&distcode, lengths, 30);
    return codes(s, &lencode, &distcode);
}

static int dynamic(Inf *s)
{
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    int16_t lengths[320];
    Huff lencode;
    Huff distcode;
    int nlen;
    int ndist;
    int ncode;
    int index;
    int err;
    nlen = (int)getbits(s, 5) + 257;
    ndist = (int)getbits(s, 5) + 1;
    ncode = (int)getbits(s, 4) + 4;
    if (s->eof) {
        return -10;
    }
    if (nlen > 286 || ndist > 30) {
        return -4;
    }
    for (index = 0; index < 19; index++) {
        lengths[order[index]] = (int16_t)(index < ncode ? getbits(s, 3) : 0u);
    }
    if (s->eof) {
        return -10;
    }
    if (construct(&lencode, lengths, 19) != 0) {
        return -5;                               /* the code-length code must be complete */
    }
    index = 0;
    while (index < nlen + ndist) {
        int sym = decode(s, &lencode);
        int len = 0;
        uint32_t rep;
        if (sym < 0) {
            return -10;
        }
        if (sym < 16) {
            lengths[index++] = (int16_t)sym;
            continue;
        }
        if (sym == 16) {
            if (index == 0) {
                return -6;                       /* no previous length */
            }
            len = lengths[index - 1];
            rep = 3u + getbits(s, 2);
        } else if (sym == 17) {
            rep = 3u + getbits(s, 3);
        } else {
            rep = 11u + getbits(s, 7);
        }
        if (s->eof) {
            return -10;
        }
        if ((uint32_t)index + rep > (uint32_t)(nlen + ndist)) {
            return -6;
        }
        while (rep-- > 0u) {
            lengths[index++] = (int16_t)len;
        }
    }
    if (lengths[256] == 0) {
        return -9;                               /* no end-of-block code */
    }
    /* an incomplete code only when it is a single code of one bit (as RFC 1951 3.2.7 permits) */
    err = construct(&lencode, lengths, nlen);
    if (err < 0 || (err > 0 && nlen != lencode.count[0] + lencode.count[1])) {
        return -7;
    }
    err = construct(&distcode, lengths + nlen, ndist);
    if (err < 0 || (err > 0 && ndist != distcode.count[0] + distcode.count[1])) {
        return -8;
    }
    return codes(s, &lencode, &distcode);
}

/* the blocks to the final one; 0 or the first error */
static int run(Inf *s)
{
    int last;
    int err;
    do {
        uint32_t type;
        last = (int)getbits(s, 1);
        type = getbits(s, 2);
        if (s->eof) {
            return -10;
        }
        err = type == 0u ? stored(s) : type == 1u ? fixed(s) : type == 2u ? dynamic(s) : -1;
        if (err != 0) {
            return err;
        }
    } while (!last);
    return 0;
}

int zip_inflate_mem(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len, size_t *used)
{
    Inf s;
    int err;
    memset(&s, 0, sizeof s);
    s.in = in;
    s.in_len = in_len;
    s.out = out;
    s.out_len = out_len;
    err = run(&s);
    inf_unread(&s);                              /* MODERN-15 */
    if (used != NULL) {
        *used = s.in_pos;
    }
    if (err == 0 && s.out_pos != out_len) {
        err = -14;
    }
    return err;
}

int zip_inflate_stream(ZipFill fill, void *fctx, ZipSink sink, void *sctx, uint8_t *out, uint64_t total, uint64_t *used)
{
    Inf s;
    int err;
    memset(&s, 0, sizeof s);
    s.fill = fill;
    s.fctx = fctx;
    s.sink = sink;
    s.sctx = sctx;
    s.out_total = total;
    if (sink != NULL) {
        s.out = (uint8_t *)host_alloc(INF_WINDOW);
        s.out_len = INF_WINDOW;
    } else {
        if (out == NULL || total > (uint64_t)SIZE_MAX) {
            return -2;
        }
        s.out = out;
        s.out_len = (size_t)total;
    }
    err = run(&s);
    if (err == 0 && sink != NULL && s.out_pos > s.flushed && sink(sctx, s.out + s.flushed, s.out_pos - s.flushed) != 0) {
        err = -15;
    }
    if (err == 0 && s.out_base + s.out_pos != total) {
        err = -14;                               /* fewer bytes than declared */
    }
    if (used != NULL) {
        *used = s.in_done + s.in_pos;
    }
    if (sink != NULL) {
        host_free(s.out);
    }
    return err;
}

int zip_inflate(const uint8_t *in, uint32_t in_len, uint8_t *out, uint32_t out_len, uint32_t *used)
{
    size_t u = 0u;
    int err = zip_inflate_mem(in, in_len, out, out_len, &u);
    if (used != NULL) {
        *used = (uint32_t)u;
    }
    return err;
}

/* ---- the archive ----------------------------------------------------------------------------- */
static uint32_t rd16(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p)
{
    return rd16(p) | (rd16(p + 2) << 16);
}

static char upper(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

static int same_name(const char *a, const char *b)
{
    for (;; a++, b++) {
        char x = *a == '\\' ? '/' : upper(*a);
        char y = *b == '\\' ? '/' : upper(*b);
        if (x != y) {
            return 0;
        }
        if (x == '\0') {
            return 1;
        }
    }
}

/* a DOS device name before the first '.' of a component of length len */
static int device_name(const char *c, size_t len)
{
    static const char *const names[] = {"CON", "PRN", "AUX", "NUL"};
    size_t b = 0u;
    size_t k;
    char u[5];
    while (b < len && c[b] != '.') {
        b++;
    }
    if (b != 3u && b != 4u) {
        return 0;
    }
    for (k = 0u; k < b; k++) {
        u[k] = upper(c[k]);
    }
    u[b] = '\0';
    if (b == 3u) {
        for (k = 0u; k < sizeof names / sizeof names[0]; k++) {
            if (strcmp(u, names[k]) == 0) {
                return 1;
            }
        }
        return 0;
    }
    return (memcmp(u, "COM", 3) == 0 || memcmp(u, "LPT", 3) == 0) && u[3] >= '1' && u[3] <= '9';
}

/* a safe relative path: components of printable characters without : * ? " < > |, none empty
 * (except a final '/' of a directory), "." or "..", ending in '.' or ' ', or a device name */
static int safe_name(const char *s)
{
    size_t n = strlen(s);
    size_t start = 0u;
    size_t i;
    if (n == 0u || s[0] == '/') {
        return 0;
    }
    for (i = 0u; i <= n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '/' || c == '\0') {
            size_t len = i - start;
            if (len == 0u) {
                if (c == '\0' && i == n && n > 0u && s[n - 1u] == '/') {
                    return 1;                    /* a directory's final '/' */
                }
                return 0;
            }
            if ((len == 1u && s[start] == '.') || (len == 2u && s[start] == '.' && s[start + 1u] == '.') ||
                s[i - 1u] == '.' || s[i - 1u] == ' ' || device_name(s + start, len)) {
                return 0;
            }
            start = i + 1u;
            continue;
        }
        if (c < 0x20u || c == 0x7Fu || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
            c == '>' || c == '|' || c == '\\') {
            return 0;
        }
    }
    return 1;
}

void zip_close(ZipArchive *z)
{
    if (z->entries != NULL) {
        host_free(z->entries);
    }
    memset(z, 0, sizeof *z);
}

/* the message first: name may point into z's entries */
static int bad(ZipArchive *z, char *err, size_t n, const char *a, const char *name, const char *b)
{
    int r = fail(err, n, a, name, b);
    zip_close(z);
    return r;
}

int zip_open(ZipArchive *z, const uint8_t *data, uint32_t size, char *err, size_t n)
{
    uint32_t eocd = 0u;
    int found = 0;
    uint32_t i;
    uint32_t count;
    uint32_t cd_size;
    uint32_t cd_off;
    uint32_t p;
    uint32_t total = 0u;
    uint32_t *order;
    memset(z, 0, sizeof *z);
    if (err != NULL && n > 0u) {
        err[0] = '\0';
    }
    if (data == NULL || size < 22u) {
        return fail(err, n, "The file is not a ZIP archive (too short).", NULL, NULL);
    }
    /* the end-of-central-directory record: the last one whose comment ends exactly at the end */
    for (i = size - 22u;; i--) {
        if (rd32(data + i) == 0x06054B50u && i + 22u + rd16(data + i + 20u) == size) {
            eocd = i;
            found = 1;
            break;
        }
        if (i == 0u || size - 22u - i >= 65535u) {
            break;
        }
    }
    if (!found) {
        return fail(err, n, "The file is not a ZIP archive (no end of central directory).", NULL,
                    NULL);
    }
    if (eocd >= 20u && rd32(data + eocd - 20u) == 0x07064B50u) {
        return fail(err, n, "The ZIP archive uses ZIP64 records, which civ64 does not read.", NULL,
                    NULL);
    }
    count = rd16(data + eocd + 10u);
    cd_size = rd32(data + eocd + 12u);
    cd_off = rd32(data + eocd + 16u);
    if (rd16(data + eocd + 4u) != 0u || rd16(data + eocd + 6u) != 0u ||
        rd16(data + eocd + 8u) != count) {
        return fail(err, n, "The ZIP archive spans several disks, which civ64 does not read.", NULL,
                    NULL);
    }
    if (count == 0xFFFFu || cd_size == 0xFFFFFFFFu || cd_off == 0xFFFFFFFFu) {
        return fail(err, n, "The ZIP archive uses ZIP64 records, which civ64 does not read.", NULL,
                    NULL);
    }
    if (cd_off > eocd || cd_size > eocd - cd_off) {
        return fail(err, n, "The ZIP archive's central directory is damaged.", NULL, NULL);
    }
    if (count > ZIP_MAX_ENTRIES) {
        return fail(err, n, "The ZIP archive has too many entries.", NULL, NULL);
    }
    z->data = data;
    z->size = size;
    z->entries = (ZipEntry *)host_alloc((size_t)(count ? count : 1u) * sizeof(ZipEntry));
    z->count = 0u;
    p = cd_off;
    for (i = 0u; i < count; i++) {
        ZipEntry *e = &z->entries[i];
        uint32_t nlen;
        uint32_t xlen;
        uint32_t clen;
        uint32_t host;
        uint32_t ext;
        uint32_t k;
        uint32_t lnlen;
        uint32_t lxlen;
        if (cd_off + cd_size - p < 46u || rd32(data + p) != 0x02014B50u) {
            return bad(z, err, n, "The ZIP archive's central directory is damaged.", NULL, NULL);
        }
        nlen = rd16(data + p + 28u);
        xlen = rd16(data + p + 30u);
        clen = rd16(data + p + 32u);
        if (cd_off + cd_size - p - 46u < nlen + xlen + clen) {
            return bad(z, err, n, "The ZIP archive's central directory is damaged.", NULL, NULL);
        }
        if (nlen == 0u || nlen > ZIP_MAX_NAME) {
            return bad(z, err, n, "A name in the ZIP archive is empty or too long.", NULL, NULL);
        }
        memcpy(e->name, data + p + 46u, nlen);
        e->name[nlen] = '\0';
        for (k = 0u; k < nlen; k++) {
            if (e->name[k] == '\\') {
                e->name[k] = '/';
            }
            if (e->name[k] == '\0') {
                return bad(z, err, n, "A name in the ZIP archive holds a NUL byte.", NULL, NULL);
            }
        }
        host = rd16(data + p + 4u) >> 8;
        e->flags = (uint16_t)rd16(data + p + 8u);
        e->method = (uint16_t)rd16(data + p + 10u);
        e->mtime = (uint16_t)rd16(data + p + 12u);
        e->mdate = (uint16_t)rd16(data + p + 14u);
        e->crc32 = rd32(data + p + 16u);
        e->csize = rd32(data + p + 20u);
        e->usize = rd32(data + p + 24u);
        ext = rd32(data + p + 38u);
        e->local_off = rd32(data + p + 42u);
        e->is_dir = e->name[nlen - 1u] == '/';
        if (e->csize == 0xFFFFFFFFu || e->usize == 0xFFFFFFFFu || e->local_off == 0xFFFFFFFFu) {
            return bad(z, err, n, "The ZIP archive uses ZIP64 sizes (", e->name, ").");
        }
        if (rd16(data + p + 34u) != 0u) {
            return bad(z, err, n, "The ZIP archive spans several disks (", e->name, ").");
        }
        if ((e->flags & 0x41u) != 0u) {
            return bad(z, err, n, "The ZIP archive's entry ", e->name, " is encrypted.");
        }
        if (e->method != 0u && e->method != 8u) {
            char m[16];
            m[0] = '\0';
            msg_num(m, sizeof m, e->method);
            (void)bad(z, err, n, "The ZIP archive's entry ", e->name, " uses compression method ");
            msg_cat(err, n, m);                  /* the name was copied before bad() freed it */
            msg_cat(err, n, "; civ64 reads only stored (0) and deflated (8) entries.");
            return -1;
        }
        if (host == 3u && ((ext >> 16) & 0xF000u) == 0xA000u) {
            return bad(z, err, n, "The ZIP archive's entry ", e->name, " is a symbolic link.");
        }
        if (!safe_name(e->name)) {
            return bad(z, err, n, "The ZIP archive's entry name ", e->name,
                       " is not a safe relative path.");
        }
        if ((e->method == 0u && e->csize != e->usize) || (e->is_dir && e->usize != 0u)) {
            return bad(z, err, n, "The ZIP archive's entry ", e->name, " has inconsistent sizes.");
        }
        if (e->usize > ZIP_MAX_ENTRY_SIZE || e->usize > ZIP_MAX_TOTAL_SIZE - total) {
            return bad(z, err, n, "The ZIP archive's entry ", e->name, " is too large.");
        }
        total += e->usize;
        /* the local header agrees with the central directory and its data end before it */
        if (e->local_off > cd_off || cd_off - e->local_off < 30u ||
            rd32(data + e->local_off) != 0x04034B50u) {
            return bad(z, err, n, "The ZIP archive's local header of ", e->name, " is damaged.");
        }
        lnlen = rd16(data + e->local_off + 26u);
        lxlen = rd16(data + e->local_off + 28u);
        if (lnlen != nlen || cd_off - e->local_off - 30u < lnlen + lxlen ||
            memcmp(data + e->local_off + 30u, data + p + 46u, nlen) != 0 ||
            rd16(data + e->local_off + 8u) != e->method) {
            return bad(z, err, n, "The ZIP archive's local header of ", e->name,
                       " disagrees with its central directory.");
        }
        e->data_off = e->local_off + 30u + lnlen + lxlen;
        if (e->csize > cd_off - e->data_off) {
            return bad(z, err, n, "The ZIP archive's entry ", e->name, " leaves the archive.");
        }
        for (k = 0u; k < i; k++) {
            if (same_name(z->entries[k].name, e->name)) {
                return bad(z, err, n, "The ZIP archive holds the name ", e->name,
                           " twice (ignoring case).");
            }
        }
        z->count = i + 1u;
        p += 46u + nlen + xlen + clen;
    }
    /* no two entries' local header and data overlap: by local offset (insertion sort) */
    order = (uint32_t *)host_alloc((size_t)(count ? count : 1u) * sizeof(uint32_t));
    for (i = 0u; i < count; i++) {
        uint32_t j = i;
        while (j > 0u && z->entries[order[j - 1u]].local_off > z->entries[i].local_off) {
            order[j] = order[j - 1u];
            j--;
        }
        order[j] = i;
    }
    for (i = 0u; i + 1u < count; i++) {
        const ZipEntry *a = &z->entries[order[i]];
        const ZipEntry *b = &z->entries[order[i + 1u]];
        if (a->data_off + a->csize > b->local_off) {
            host_free(order);
            return bad(z, err, n, "The ZIP archive's entries overlap (", b->name, ").");
        }
    }
    host_free(order);
    return 0;
}

int zip_find(const ZipArchive *z, const char *name)
{
    uint32_t i;
    for (i = 0u; i < z->count; i++) {
        if (same_name(z->entries[i].name, name)) {
            return (int)i;
        }
    }
    return -1;
}

int zip_find_base(const ZipArchive *z, const char *name, size_t *prefix)
{
    int found = -1;
    uint32_t i;
    for (i = 0u; i < z->count; i++) {
        const char *full = z->entries[i].name;
        const char *base = strrchr(full, '/');
        base = base != NULL ? base + 1 : full;
        if (!z->entries[i].is_dir && same_name(base, name)) {
            if (found >= 0) {
                return -2;
            }
            found = (int)i;
            if (prefix != NULL) {
                *prefix = (size_t)(base - full);
            }
        }
    }
    return found;
}

int zip_extract(const ZipArchive *z, uint32_t index, uint8_t *out, char *err, size_t n)
{
    const ZipEntry *e;
    if (err != NULL && n > 0u) {
        err[0] = '\0';
    }
    if (index >= z->count) {
        return fail(err, n, "No such entry in the ZIP archive.", NULL, NULL);
    }
    e = &z->entries[index];
    if (e->method == 0u) {
        memcpy(out, z->data + e->data_off, e->usize);
    } else if (zip_inflate(z->data + e->data_off, e->csize, out, e->usize, NULL) != 0) {
        return fail(err, n, "The ZIP archive's entry ", e->name, " is damaged (its data do not inflate).");
    }
    if (zip_crc32(0u, out, e->usize) != e->crc32) {
        return fail(err, n, "The ZIP archive's entry ", e->name, " is damaged (CRC-32 mismatch).");
    }
    return 0;
}
