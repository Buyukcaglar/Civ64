/*
 * test_zip.c - the ZIP reader and raw DEFLATE decoder of phase R (res/zip.h; extension track,
 * STATUS.md "Extension track", ext-X0-acceptance.md D9/D25).  Synthetic data only, never original
 * files: zlib-made DEFLATE streams of generated inputs (zip_vectors.h, gen_zip_vectors.py),
 * hand-built fixed-Huffman and stored streams (the window's edge, invalid codes), archives built
 * here with one field changed per refusal case, and deterministic bit-flip fuzzing (for the
 * Asan build: every result must be a clean success or a clean error).
 *
 * Usage: test_zip <gamedata> <outdir>   (both unused; the common test-program arguments)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../res/zip.h"
#include "zip_vectors.h"

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

/* ---- the plain inputs (gen_zip_vectors.py plain()) ------------------------------------------ */
static const char *const g_vocab[32] = {
    "the",    "civ",    "city",   "unit",    "map",     "king",    "road",    "river",
    "ocean",  "grass",  "hills",  "forest",  "plains",  "desert",  "tundra",  "swamp",
    "jungle", "arctic", "settler", "militia", "phalanx", "trireme", "chariot", "palace",
    "granary", "temple", "barracks", "library", "market", "wonder", "bronze", "alphabet"};

static uint8_t *zv_plain(int kind, uint32_t n)
{
    uint8_t *p = (uint8_t *)malloc(n + 16u);
    uint32_t i = 0u;
    uint32_t st;
    if (p == NULL) {
        exit(3);
    }
    switch (kind) {
    case 1:
        for (i = 0u; i < n; i++) {
            p[i] = (uint8_t)"hello civ64 "[i % 12u];
        }
        break;
    case 2:
        st = 12345u;
        while (i < n) {
            const char *w;
            st = (st * 1103515245u + 12345u) & 0x7FFFFFFFu;
            for (w = g_vocab[(st >> 16) & 31u]; *w != '\0' && i < n; w++) {
                p[i++] = (uint8_t)*w;
            }
            if (i < n) {
                p[i++] = (uint8_t)(((st >> 8) & 7u) == 0u ? '\n' : ' ');
            }
        }
        break;
    case 3:
        st = 777u;
        for (i = 0u; i < n; i++) {
            st = (st * 1103515245u + 12345u) & 0x7FFFFFFFu;
            p[i] = (uint8_t)((st >> 16) & 0xFFu);
        }
        break;
    case 4:
        memset(p, 'A', n);
        break;
    default:
        break;
    }
    return p;
}

static const ZipVector *vec(const char *name)
{
    size_t i;
    for (i = 0u; i < sizeof g_zip_vectors / sizeof g_zip_vectors[0]; i++) {
        if (strcmp(g_zip_vectors[i].name, name) == 0) {
            return &g_zip_vectors[i];
        }
    }
    printf("FAIL: no vector %s\n", name);
    exit(3);
}

static uint32_t g_rng = 20261010u;
static uint32_t rnd(void)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return g_rng >> 8;
}

/* ---- CRC-32 and the zlib-made vectors -------------------------------------------------------- */
static void test_crc(void)
{
    const uint8_t check[] = "123456789";
    uint32_t c = zip_crc32(0u, check, 9u);
    CHECK(c == 0xCBF43926u, "crc32(123456789) = %08X", (unsigned)c);
    c = zip_crc32(zip_crc32(0u, check, 4u), check + 4, 5u);
    CHECK(c == 0xCBF43926u, "crc32 in two parts = %08X", (unsigned)c);
    CHECK(zip_crc32(0u, check, 0u) == 0u, "crc32 of nothing");
}

static void test_vectors(void)
{
    size_t v;
    for (v = 0u; v < sizeof g_zip_vectors / sizeof g_zip_vectors[0]; v++) {
        const ZipVector *z = &g_zip_vectors[v];
        uint8_t *plain = zv_plain(z->kind, z->size);
        uint8_t *out = (uint8_t *)malloc(z->size + 16u);
        uint32_t used = 0u;
        uint32_t cut;
        uint32_t step;
        int r;
        if (out == NULL) {
            exit(3);
        }
        CHECK(zip_crc32(0u, plain, z->size) == z->crc, "%s: plain input's CRC", z->name);
        if (z->btype >= 0) {
            CHECK(((z->data[0] >> 1) & 3) == z->btype, "%s: first block type", z->name);
        }
        r = zip_inflate(z->data, z->clen, out, z->size, &used);
        CHECK(r == 0, "%s: inflate %d", z->name, r);
        CHECK(used == z->clen, "%s: used %u of %u", z->name, (unsigned)used, (unsigned)z->clen);
        CHECK(memcmp(out, plain, z->size) == 0, "%s: output", z->name);
        if (z->size > 0u) {
            r = zip_inflate(z->data, z->clen, out, z->size - 1u, NULL);
            CHECK(r < 0, "%s: one byte too little room accepted", z->name);
        }
        r = zip_inflate(z->data, z->clen, out, z->size + 1u, NULL);
        CHECK(r < 0, "%s: one byte fewer than declared accepted", z->name);
        /* every truncation fails (a stride over the long streams) */
        step = z->clen > 2000u ? 97u : 1u;
        for (cut = 0u; cut < z->clen; cut += step) {
            r = zip_inflate(z->data, cut, out, z->size, NULL);
            CHECK(r < 0, "%s: truncated to %u accepted", z->name, (unsigned)cut);
        }
        free(out);
        free(plain);
    }
}

/* ---- hand-built streams ------------------------------------------------------------------------ */
typedef struct BW {
    uint8_t *buf;
    uint32_t bits;
} BW;

static void bw_put(BW *w, uint32_t v, int n)        /* LSB first: header fields, extra bits */
{
    int i;
    for (i = 0; i < n; i++) {
        uint32_t byte = w->bits >> 3;
        if ((w->bits & 7u) == 0u) {
            w->buf[byte] = 0u;
        }
        w->buf[byte] |= (uint8_t)(((v >> i) & 1u) << (w->bits & 7u));
        w->bits++;
    }
}

static void bw_huff(BW *w, uint32_t code, int len) /* Huffman codes: MSB first */
{
    int i;
    for (i = len - 1; i >= 0; i--) {
        bw_put(w, (code >> i) & 1u, 1);
    }
}

static void fx_sym(BW *w, int sym)                  /* the fixed literal/length code */
{
    if (sym < 144) {
        bw_huff(w, 0x30u + (uint32_t)sym, 8);
    } else if (sym < 256) {
        bw_huff(w, 0x190u + (uint32_t)(sym - 144), 9);
    } else if (sym < 280) {
        bw_huff(w, (uint32_t)(sym - 256), 7);
    } else {
        bw_huff(w, 0xC0u + (uint32_t)(sym - 280), 8);
    }
}

static const uint16_t g_lb[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                  31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t g_le[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t g_db[30] = {1,    2,    3,    4,    5,    7,     9,     13,    17,  25,
                                  33,   49,   65,   97,   129,  193,   257,   385,   513, 769,
                                  1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t g_de[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static void fx_match(BW *w, int len, int dist)
{
    int i = 28;
    int d = 29;
    while (g_lb[i] > len) {
        i--;
    }
    if (len == 258) {
        i = 28;
    } else if (i == 28) {
        i = 27;                                      /* 227..257 use code 284 */
    }
    fx_sym(w, 257 + i);
    bw_put(w, (uint32_t)(len - g_lb[i]), g_le[i]);
    while (g_db[d] > dist) {
        d--;
    }
    bw_huff(w, (uint32_t)d, 5);
    bw_put(w, (uint32_t)(dist - g_db[d]), g_de[d]);
}

static void test_hand_built(void)
{
    static uint8_t in[200000];
    static uint8_t out[140000];
    static uint8_t want[140000];
    BW w;
    uint32_t i;
    uint32_t n;
    int r;
    w.buf = in;

    /* "abc" then a 258-byte copy at distance 3 */
    w.bits = 0u;
    bw_put(&w, 1u, 1);
    bw_put(&w, 1u, 2);
    fx_sym(&w, 'a');
    fx_sym(&w, 'b');
    fx_sym(&w, 'c');
    fx_match(&w, 258, 3);
    fx_sym(&w, 256);
    for (i = 0u; i < 261u; i++) {
        want[i] = (uint8_t)("abc"[i % 3u]);
    }
    r = zip_inflate(in, (w.bits + 7u) / 8u, out, 261u, NULL);
    CHECK(r == 0 && memcmp(out, want, 261u) == 0, "fixed: abc + (258, 3): %d", r);

    /* every length 3..258 at distance 1 */
    w.bits = 0u;
    bw_put(&w, 1u, 1);
    bw_put(&w, 1u, 2);
    fx_sym(&w, 'z');
    n = 1u;
    for (i = 3u; i <= 258u; i++) {
        fx_match(&w, (int)i, 1);
        n += i;
    }
    fx_sym(&w, 256);
    memset(want, 'z', n);
    r = zip_inflate(in, (w.bits + 7u) / 8u, out, n, NULL);
    CHECK(r == 0 && memcmp(out, want, n) == 0, "fixed: lengths 3..258: %d", r);

    /* distance 32768, the window's edge, and one beyond the output */
    w.bits = 0u;
    bw_put(&w, 1u, 1);
    bw_put(&w, 1u, 2);
    for (i = 0u; i < 32768u; i++) {
        want[i] = (uint8_t)(rnd() & 0xFFu);
        fx_sym(&w, want[i]);
    }
    fx_match(&w, 100, 32768);
    fx_sym(&w, 256);
    memcpy(want + 32768, want, 100u);
    r = zip_inflate(in, (w.bits + 7u) / 8u, out, 32868u, NULL);
    CHECK(r == 0 && memcmp(out, want, 32868u) == 0, "fixed: distance 32768: %d", r);

    w.bits = 0u;
    bw_put(&w, 1u, 1);
    bw_put(&w, 1u, 2);
    fx_sym(&w, 'a');
    fx_match(&w, 3, 2);
    fx_sym(&w, 256);
    r = zip_inflate(in, (w.bits + 7u) / 8u, out, 4u, NULL);
    CHECK(r < 0, "fixed: distance beyond the output accepted");

    /* length codes 286, 287 and distance codes 30, 31 */
    for (i = 286u; i <= 287u; i++) {
        w.bits = 0u;
        bw_put(&w, 1u, 1);
        bw_put(&w, 1u, 2);
        fx_sym(&w, 'a');
        fx_sym(&w, (int)i);
        bw_huff(&w, 0u, 5);
        fx_sym(&w, 256);
        r = zip_inflate(in, (w.bits + 7u) / 8u, out, 4u, NULL);
        CHECK(r < 0, "fixed: length code %u accepted", (unsigned)i);
    }
    for (i = 30u; i <= 31u; i++) {
        w.bits = 0u;
        bw_put(&w, 1u, 1);
        bw_put(&w, 1u, 2);
        fx_sym(&w, 'a');
        fx_sym(&w, 257);
        bw_huff(&w, i, 5);
        fx_sym(&w, 256);
        r = zip_inflate(in, (w.bits + 7u) / 8u, out, 4u, NULL);
        CHECK(r < 0, "fixed: distance code %u accepted", (unsigned)i);
    }

    /* block type 3; a stream without its final block */
    w.bits = 0u;
    bw_put(&w, 1u, 1);
    bw_put(&w, 3u, 2);
    r = zip_inflate(in, 1u, out, 0u, NULL);
    CHECK(r < 0, "block type 3 accepted");
    w.bits = 0u;
    bw_put(&w, 0u, 1);
    bw_put(&w, 1u, 2);
    fx_sym(&w, 'a');
    fx_sym(&w, 256);
    r = zip_inflate(in, (w.bits + 7u) / 8u, out, 1u, NULL);
    CHECK(r < 0, "no final block accepted");

    /* stored: two blocks of 65535 + 4465 bytes, and a bad NLEN */
    n = 0u;
    for (i = 0u; i < 2u; i++) {
        uint32_t len = i == 0u ? 65535u : 4465u;
        in[n++] = (uint8_t)(i == 1u ? 1u : 0u);  /* BFINAL, BTYPE 00, then the byte boundary */
        in[n++] = (uint8_t)(len & 0xFFu);
        in[n++] = (uint8_t)(len >> 8);
        in[n++] = (uint8_t)(~len & 0xFFu);
        in[n++] = (uint8_t)((~len >> 8) & 0xFFu);
        memcpy(in + n, want, len);
        memcpy(out + 70000u, want, 0u);
        n += len;
    }
    memcpy(want + 65535, want, 4465u);
    r = zip_inflate(in, n, out, 70000u, NULL);
    CHECK(r == 0 && memcmp(out, want, 70000u) == 0, "stored: two blocks: %d", r);
    in[3] ^= 1u;
    r = zip_inflate(in, n, out, 70000u, NULL);
    CHECK(r < 0, "stored: bad NLEN accepted");

    /* dynamic header fields out of range (on the zlib-made Huffman-only stream) */
    {
        const ZipVector *z = vec("huffman");
        memcpy(in, z->data, z->clen);
        in[0] = (uint8_t)(in[0] | 0xF8u);            /* HLIT 31: 288 codes */
        r = zip_inflate(in, z->clen, out, z->size, NULL);
        CHECK(r < 0, "dynamic: HLIT 31 accepted");
        memcpy(in, z->data, z->clen);
        in[1] = (uint8_t)(in[1] | 0x1Fu);            /* HDIST 31: 32 codes */
        r = zip_inflate(in, z->clen, out, z->size, NULL);
        CHECK(r < 0, "dynamic: HDIST 31 accepted");
    }
}

/* ---- fuzzing: every result is a clean success or a clean error (Asan watches) --------------- */
static void test_fuzz(void)
{
    static uint8_t in[16384];
    size_t v;
    int ok = 0;
    int bad = 0;
    for (v = 0u; v < sizeof g_zip_vectors / sizeof g_zip_vectors[0]; v++) {
        const ZipVector *z = &g_zip_vectors[v];
        uint8_t *out = (uint8_t *)malloc(z->size + 1u);
        int k;
        if (out == NULL || z->clen > sizeof in) {
            exit(3);
        }
        for (k = 0; k < 200; k++) {
            int flips = 1 + (int)(rnd() % 4u);
            int f;
            uint32_t used = 0u;
            int r;
            memcpy(in, z->data, z->clen);
            for (f = 0; f < flips; f++) {
                uint32_t bit = rnd() % (z->clen * 8u);
                in[bit >> 3] ^= (uint8_t)(1u << (bit & 7u));
            }
            r = zip_inflate(in, z->clen, out, z->size, &used);
            CHECK(r <= 0 && used <= z->clen, "fuzz %s/%d: result %d used %u", z->name, k, r,
                  (unsigned)used);
            if (r == 0) {
                ok++;
            } else {
                bad++;
            }
        }
        free(out);
    }
    for (v = 0u; v < 300u; v++) {                    /* random bytes as a stream */
        static uint8_t out[4096];
        uint32_t len = 1u + rnd() % 2000u;
        uint32_t i;
        int r;
        for (i = 0u; i < len; i++) {
            in[i] = (uint8_t)rnd();
        }
        r = zip_inflate(in, len, out, rnd() % sizeof out, NULL);
        CHECK(r <= 0, "fuzz random/%u: result %d", (unsigned)v, r);
    }
    printf("fuzz: %d mutated streams inflated to the declared size, %d refused\n", ok, bad);
}

/* ---- archives -------------------------------------------------------------------------------- */
typedef struct ZE {
    const char *name;
    uint32_t nlen;                  /* 0: strlen(name) */
    uint16_t method;
    uint16_t flags;                 /* bit 3: a data descriptor follows the data */
    const uint8_t *cdata;
    uint32_t clen;
    uint32_t usize;
    uint32_t crc;
} ZE;

static uint8_t g_buf[1u << 18];
static uint32_t g_loc[16];          /* the local headers */
static uint32_t g_cen[16];          /* the central entries */
static uint32_t g_cd;               /* the central directory */
static uint32_t g_eocd;

static void p16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void p32(uint8_t *p, uint32_t v)
{
    p16(p, v & 0xFFFFu);
    p16(p + 2, v >> 16);
}

/* builds an archive of n entries into g_buf (zip64_locator: a ZIP64 locator before the EOCD) */
static uint32_t build(const ZE *e, int n, const char *comment, int zip64_locator)
{
    uint32_t p = 0u;
    int i;
    uint32_t clen = comment != NULL ? (uint32_t)strlen(comment) : 0u;
    for (i = 0; i < n; i++) {
        uint32_t nl = e[i].nlen != 0u ? e[i].nlen : (uint32_t)strlen(e[i].name);
        int dd = (e[i].flags & 8u) != 0u;
        g_loc[i] = p;
        p32(g_buf + p, 0x04034B50u);
        p16(g_buf + p + 4, 20u);
        p16(g_buf + p + 6, e[i].flags);
        p16(g_buf + p + 8, e[i].method);
        p32(g_buf + p + 10, 0u);
        p32(g_buf + p + 14, dd ? 0u : e[i].crc);
        p32(g_buf + p + 18, dd ? 0u : e[i].clen);
        p32(g_buf + p + 22, dd ? 0u : e[i].usize);
        p16(g_buf + p + 26, nl);
        p16(g_buf + p + 28, 0u);
        memcpy(g_buf + p + 30, e[i].name, nl);
        p += 30u + nl;
        memcpy(g_buf + p, e[i].cdata, e[i].clen);
        p += e[i].clen;
        if (dd) {
            p32(g_buf + p, 0x08074B50u);
            p32(g_buf + p + 4, e[i].crc);
            p32(g_buf + p + 8, e[i].clen);
            p32(g_buf + p + 12, e[i].usize);
            p += 16u;
        }
    }
    g_cd = p;
    for (i = 0; i < n; i++) {
        uint32_t nl = e[i].nlen != 0u ? e[i].nlen : (uint32_t)strlen(e[i].name);
        g_cen[i] = p;
        p32(g_buf + p, 0x02014B50u);
        p16(g_buf + p + 4, 0x0014u);                 /* made by MS-DOS, 2.0 */
        p16(g_buf + p + 6, 20u);
        p16(g_buf + p + 8, e[i].flags);
        p16(g_buf + p + 10, e[i].method);
        p32(g_buf + p + 12, 0u);
        p32(g_buf + p + 16, e[i].crc);
        p32(g_buf + p + 20, e[i].clen);
        p32(g_buf + p + 24, e[i].usize);
        p16(g_buf + p + 28, nl);
        p16(g_buf + p + 30, 0u);
        p16(g_buf + p + 32, 0u);
        p16(g_buf + p + 34, 0u);
        p16(g_buf + p + 36, 0u);
        p32(g_buf + p + 38, 0u);
        p32(g_buf + p + 42, g_loc[i]);
        memcpy(g_buf + p + 46, e[i].name, nl);
        p += 46u + nl;
    }
    if (zip64_locator) {
        p32(g_buf + p, 0x07064B50u);
        memset(g_buf + p + 4, 0, 16u);
        p += 20u;
    }
    g_eocd = p;
    p32(g_buf + p, 0x06054B50u);
    p16(g_buf + p + 4, 0u);
    p16(g_buf + p + 6, 0u);
    p16(g_buf + p + 8, (uint32_t)n);
    p16(g_buf + p + 10, (uint32_t)n);
    p32(g_buf + p + 12, (zip64_locator ? g_eocd - 20u : g_eocd) - g_cd);
    p32(g_buf + p + 16, g_cd);
    p16(g_buf + p + 20, clen);
    if (clen != 0u) {
        memcpy(g_buf + p + 22, comment, clen);
    }
    return p + 22u + clen;
}

static uint8_t *g_hello;            /* kind 1, 200 bytes */
static ZE g_set[5];

static void make_set(void)
{
    const ZipVector *words = vec("words");
    const ZipVector *fixed = vec("fixed");
    const ZipVector *empty = vec("empty");
    static const uint8_t none[1] = {0};
    g_hello = zv_plain(1, 200u);
    g_set[0].name = "CIV.EXE";
    g_set[0].method = 0u;
    g_set[0].cdata = g_hello;
    g_set[0].clen = 200u;
    g_set[0].usize = 200u;
    g_set[0].crc = zip_crc32(0u, g_hello, 200u);
    g_set[1].name = "data/";
    g_set[1].cdata = none;
    g_set[2].name = "data\\WORDS.TXT";
    g_set[2].method = 8u;
    g_set[2].cdata = words->data;
    g_set[2].clen = words->clen;
    g_set[2].usize = words->size;
    g_set[2].crc = words->crc;
    g_set[3].name = "Fixed.bin";
    g_set[3].method = 8u;
    g_set[3].cdata = fixed->data;
    g_set[3].clen = fixed->clen;
    g_set[3].usize = fixed->size;
    g_set[3].crc = fixed->crc;
    g_set[4].name = "empty.txt";
    g_set[4].method = 8u;
    g_set[4].cdata = empty->data;
    g_set[4].clen = empty->clen;
    g_set[4].usize = 0u;
    g_set[4].crc = 0u;
}

/* opens g_buf[0..size): expects a refusal whose message holds `want` */
static void refused(uint32_t size, const char *want, const char *what)
{
    ZipArchive z;
    char err[512];
    int r = zip_open(&z, g_buf, size, err, sizeof err);
    CHECK(r == -1, "%s: accepted", what);
    CHECK(strstr(err, want) != NULL, "%s: message \"%s\" lacks \"%s\"", what, err, want);
    CHECK(z.entries == NULL && z.count == 0u, "%s: archive not emptied", what);
}

static void test_archive_valid(void)
{
    ZipArchive z;
    char err[512];
    uint32_t size;
    int i;
    int r;
    ZE dd[5];
    for (i = 0; i < 2; i++) {
        memcpy(dd, g_set, sizeof dd);
        if (i == 1) {
            int k;
            for (k = 0; k < 5; k++) {
                dd[k].flags = 8u;                    /* data descriptors */
            }
        }
        size = build(dd, 5, i == 0 ? "a comment with PK\x05\x06 inside" : NULL, 0);
        r = zip_open(&z, g_buf, size, err, sizeof err);
        CHECK(r == 0, "valid archive %d: %s", i, err);
        if (r != 0) {
            continue;
        }
        CHECK(z.count == 5u, "valid archive %d: count %u", i, (unsigned)z.count);
        CHECK(strcmp(z.entries[2].name, "data/WORDS.TXT") == 0, "backslash kept: %s",
              z.entries[2].name);
        CHECK(z.entries[1].is_dir && !z.entries[0].is_dir, "directory flag");
        CHECK(zip_find(&z, "civ.exe") == 0, "find civ.exe");
        CHECK(zip_find(&z, "DATA/words.txt") == 2, "find DATA/words.txt");
        CHECK(zip_find(&z, "data\\words.txt") == 2, "find data\\words.txt");
        CHECK(zip_find(&z, "fixed.BIN") == 3, "find fixed.BIN");
        CHECK(zip_find(&z, "civ.ex") == -1 && zip_find(&z, "nope") == -1, "find absent names");
        {
            int k;
            for (k = 0; k < 5; k++) {
                uint32_t us = z.entries[k].usize;
                uint8_t *out = (uint8_t *)malloc(us + 1u);
                uint8_t *want = NULL;
                if (out == NULL) {
                    exit(3);
                }
                r = zip_extract(&z, (uint32_t)k, out, err, sizeof err);
                CHECK(r == 0, "extract %d/%d: %s", i, k, err);
                if (k == 0) {
                    want = zv_plain(1, 200u);
                } else if (k == 2) {
                    want = zv_plain(2, vec("words")->size);
                } else if (k == 3) {
                    want = zv_plain(2, vec("fixed")->size);
                }
                if (want != NULL) {
                    CHECK(memcmp(out, want, us) == 0, "extract %d/%d: bytes", i, k);
                    free(want);
                }
                free(out);
            }
        }
        r = zip_extract(&z, 5u, NULL, err, sizeof err);
        CHECK(r == -1, "extract beyond the entries");
        zip_close(&z);
        CHECK(z.entries == NULL && z.count == 0u, "zip_close empties");
    }

    /* an empty archive: only the end record */
    size = build(g_set, 0, NULL, 0);
    r = zip_open(&z, g_buf, size, err, sizeof err);
    CHECK(r == 0 && z.count == 0u, "empty archive: %d %s", r, err);
    zip_close(&z);

    /* names that are safe */
    {
        static const char *const ok[] = {"CONFIG.SYS", "dir/sub/file.x", "a.b.c", "AUX1.TXT",
                                         "LPT0", "\xC3\x9Cn\xC3\xAF.txt", "x/"};
        size_t k;
        for (k = 0u; k < sizeof ok / sizeof ok[0]; k++) {
            ZE one;
            memset(&one, 0, sizeof one);
            one.name = ok[k];
            one.cdata = g_hello;
            size = build(&one, 1, NULL, 0);
            r = zip_open(&z, g_buf, size, err, sizeof err);
            CHECK(r == 0, "safe name %s refused: %s", ok[k], err);
            zip_close(&z);
        }
    }
}

static void test_archive_refused(void)
{
    ZE two[2];
    ZE many[9];
    uint32_t size;
    int k;

    refused(21u, "too short", "21 bytes");
    size = build(g_set, 5, NULL, 0);
    g_buf[size] = 0u;
    refused(size + 1u, "no end of central directory", "a byte after the end record");
    size = build(g_set, 5, NULL, 1);
    refused(size, "ZIP64", "ZIP64 locator");
    size = build(g_set, 5, NULL, 0);
    p16(g_buf + g_eocd + 4, 1u);
    refused(size, "several disks", "disk number 1");
    size = build(g_set, 5, NULL, 0);
    p16(g_buf + g_eocd + 8, 0xFFFFu);
    p16(g_buf + g_eocd + 10, 0xFFFFu);
    refused(size, "ZIP64", "count 0xFFFF");
    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_eocd + 16, g_eocd + 1u);
    refused(size, "central directory is damaged", "directory beyond its end record");
    size = build(g_set, 5, NULL, 0);
    p16(g_buf + g_eocd + 8, 6u);
    p16(g_buf + g_eocd + 10, 6u);
    refused(size, "central directory is damaged", "6 declared, 5 present");
    size = build(g_set, 0, NULL, 0);
    p16(g_buf + g_eocd + 8, 5000u);
    p16(g_buf + g_eocd + 10, 5000u);
    refused(size, "too many entries", "5000 entries");
    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_eocd + 12, g_eocd - g_cd - 10u);
    refused(size, "central directory is damaged", "directory size short");

    size = build(g_set, 5, NULL, 0);
    g_buf[g_cen[2] + 8] |= 1u;
    refused(size, "data/WORDS.TXT is encrypted", "encrypted");
    size = build(g_set, 5, NULL, 0);
    p16(g_buf + g_cen[3] + 10, 12u);
    p16(g_buf + g_loc[3] + 8, 12u);
    refused(size, "Fixed.bin uses compression method 12", "bzip2");
    size = build(g_set, 5, NULL, 0);
    p16(g_buf + g_cen[0] + 4, 0x031Eu);
    p32(g_buf + g_cen[0] + 38, 0xA1FF0000u);
    refused(size, "CIV.EXE is a symbolic link", "symbolic link");
    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_cen[0] + 20, 201u);
    refused(size, "inconsistent sizes", "stored sizes differ");
    {
        ZE d;
        memset(&d, 0, sizeof d);
        d.name = "d/";
        d.cdata = g_hello;
        d.clen = 3u;
        d.usize = 3u;
        size = build(&d, 1, NULL, 0);
        refused(size, "d/ has inconsistent sizes", "directory with data");
    }
    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_cen[2] + 24, ZIP_MAX_ENTRY_SIZE + 1u);
    refused(size, "too large", "one entry over 64 MiB");
    for (k = 0; k < 9; k++) {
        static char names[9][4] = {"e0", "e1", "e2", "e3", "e4", "e5", "e6", "e7", "e8"};
        memcpy(&many[k], &g_set[4], sizeof many[k]);
        many[k].name = names[k];
    }
    size = build(many, 9, NULL, 0);
    for (k = 0; k < 9; k++) {
        p32(g_buf + g_cen[k] + 24, 60u * 1024u * 1024u);
    }
    refused(size, "e8 is too large", "540 MiB in all");
    size = build(g_set, 5, NULL, 0);
    g_buf[g_loc[3] + 30] = 'f';
    refused(size, "disagrees", "local name differs");
    size = build(g_set, 5, NULL, 0);
    p16(g_buf + g_loc[3] + 8, 0u);
    refused(size, "disagrees", "local method differs");
    size = build(g_set, 5, NULL, 0);
    g_buf[g_loc[2]] = 'Q';
    refused(size, "local header of data/WORDS.TXT is damaged", "local signature");
    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_cen[3] + 20, 0x00100000u);
    refused(size, "leaves the archive", "compressed size beyond the directory");
    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_cen[2] + 20, g_set[2].clen + 10u);
    refused(size, "overlap", "data running into the next local header");
    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_cen[4] + 42, g_loc[3]);
    refused(size, "disagrees", "two entries at one local header");

    /* names */
    {
        static const char *const unsafe[] = {"/abs",  "C:/x",   "../x", "a/../b", "a//b", "a/./b",
                                             "x.",    "x ",     "CON",  "con.txt", "LPT1.DAT",
                                             "COM9",  "nul",    "a*b",  "a?b",    "a|b",  "a<b",
                                             "a>b",   "a\"b",   "a\x01" "b", "a\\..\\b", ".",
                                             "/",     "a/\\b"};
        size_t i;
        for (i = 0u; i < sizeof unsafe / sizeof unsafe[0]; i++) {
            ZE one;
            char what[64];
            memset(&one, 0, sizeof one);
            one.name = unsafe[i];
            one.cdata = g_hello;
            size = build(&one, 1, NULL, 0);
            snprintf(what, sizeof what, "unsafe name %u", (unsigned)i);
            refused(size, "not a safe relative path", what);
        }
    }
    {
        static char longname[ZIP_MAX_NAME + 2u];
        ZE one;
        memset(longname, 'n', ZIP_MAX_NAME + 1u);
        memset(&one, 0, sizeof one);
        one.name = longname;
        one.cdata = g_hello;
        size = build(&one, 1, NULL, 0);
        refused(size, "empty or too long", "256-byte name");
        one.name = "a\0b";
        one.nlen = 3u;
        size = build(&one, 1, NULL, 0);
        refused(size, "NUL", "NUL in a name");
    }
    memset(two, 0, sizeof two);
    two[0].name = "Civ.exe";
    two[0].cdata = g_hello;
    two[1].name = "CIV.EXE";
    two[1].cdata = g_hello;
    size = build(two, 2, NULL, 0);
    refused(size, "twice", "names differing in case");
    two[0].name = "a/b";
    two[1].name = "A\\B";
    size = build(two, 2, NULL, 0);
    refused(size, "twice", "names differing in case and separator");
}

static void test_extract_refused(void)
{
    ZipArchive z;
    char err[512];
    uint32_t size;
    uint8_t *out = (uint8_t *)malloc(vec("words")->size + 1u);
    int r;
    if (out == NULL) {
        exit(3);
    }
    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_cen[2] + 16, g_set[2].crc ^ 1u);
    r = zip_open(&z, g_buf, size, err, sizeof err);
    CHECK(r == 0, "crc case opens: %s", err);
    r = zip_extract(&z, 2u, out, err, sizeof err);
    CHECK(r == -1 && strstr(err, "CRC-32 mismatch") != NULL, "crc mismatch: %d %s", r, err);
    r = zip_extract(&z, 0u, out, err, sizeof err);
    CHECK(r == 0, "other entries still extract: %s", err);
    zip_close(&z);

    size = build(g_set, 5, NULL, 0);
    p32(g_buf + g_cen[2] + 24, g_set[2].usize + 1u);
    r = zip_open(&z, g_buf, size, err, sizeof err);
    CHECK(r == 0, "size case opens: %s", err);
    r = zip_extract(&z, 2u, out, err, sizeof err);
    CHECK(r == -1 && strstr(err, "do not inflate") != NULL, "declared size + 1: %d %s", r, err);
    zip_close(&z);

    size = build(g_set, 5, NULL, 0);
    g_buf[g_loc[2] + 30u + 14u + g_set[2].clen / 2u] ^= 0x5Au;
    r = zip_open(&z, g_buf, size, err, sizeof err);
    CHECK(r == 0, "corrupt-data case opens: %s", err);
    r = zip_extract(&z, 2u, out, err, sizeof err);
    CHECK(r == -1 && strstr(err, "data/WORDS.TXT is damaged") != NULL, "corrupt data: %d %s", r,
          err);
    zip_close(&z);
    free(out);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_crc();
    test_vectors();
    test_hand_built();
    test_fuzz();
    make_set();
    test_archive_valid();
    test_archive_refused();
    test_extract_refused();
    free(g_hello);
    printf("%s test_zip: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
