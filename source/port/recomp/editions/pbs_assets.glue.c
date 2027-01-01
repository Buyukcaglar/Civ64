/*
 * pbs_assets.glue.c - the Windows Birth's pictures and captions for BS (pbs_assets.h), civ64's part: the resource files'
 * reader (the Macintosh resource format), the store and its messages.  A picture is decoded, and its colour table built,
 * by the routines of the builder's civ.exe (LoadGifPicture 10B8:11BC with PicDecompress 10B8:158C), which
 * recomp/editions16.py puts at the mark below.  Portable C.
 *
 * Reads only through host_data_read (once per file, before the emulation starts) and writes only its own memory: no w16
 * call, no emulated memory, no clock, no random number (P0, O4).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pbs_assets.h"

/* ---- big-endian reads ------------------------------------------------------------------------- */
static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* [pos, pos + n) inside [0, lim) */
static int within(uint32_t pos, uint32_t n, uint32_t lim)
{
    return pos <= lim && n <= lim - pos;
}

/* ---- the resource map (OpenResFile 1190:0000, AddRFileFromImage 1190:1692) ---------------------- */
int pbs_rsc_find(const uint8_t *img, uint32_t len, const char type[4], int16_t id, uint32_t *off,
                 uint32_t *rlen)
{
    uint32_t lim = len < PBS_IMAGE_MAX ? len : PBS_IMAGE_MAX;
    uint32_t data_off, map_off, cursor;
    uint16_t type_list, ntypes, t;
    int found = 0;
    if (img == NULL || lim < 16u) {
        return -1;
    }
    data_off = be32(img);                   /* AddRFileFromImage 1190:173D, 1190:1755 */
    map_off = be32(img + 4);
    if (!within(map_off, 0x1Eu, lim)) {
        return -1;
    }
    type_list = be16(img + map_off + 0x18u);           /* 1190:0173 (+ 16h attributes, 1190:17A4) */
    ntypes = (uint16_t)(be16(img + map_off + 0x1Cu) + 1u);   /* 1190:0191: read at map + 1Ch */
    cursor = map_off + 0x1Eu;
    for (t = 1u; t <= ntypes && t != 0u; t++) {
        uint16_t nres, k;
        uint32_t refs;
        int match;
        if (!within(cursor, 8u, lim)) {
            return -1;
        }
        match = memcmp(img + cursor, type, 4u) == 0;
        nres = (uint16_t)(be16(img + cursor + 4u) + 1u);   /* 1190:01EE */
        refs = map_off + type_list + be16(img + cursor + 6u);   /* 1190:0242: map + list + refs */
        cursor += 8u;
        for (k = 1u; k <= nres && k != 0u; k++) {
            uint32_t r = refs + 12u * (uint32_t)(k - 1u);
            uint32_t doff, pos, n;
            if (!within(r, 12u, lim)) {
                return -1;
            }
            if (!match || (int16_t)be16(img + r) != id) {
                continue;
            }
            /* the 3-byte big-endian data offset (1190:02F8..0330), then the length at the file's data
             * offset + it (1190:0464); RestoMem reads the bytes after the length from the file */
            doff = ((uint32_t)img[r + 5u] << 16) | ((uint32_t)img[r + 6u] << 8) | img[r + 7u];
            pos = data_off + doff;
            if (pos < data_off || !within(pos, 4u, lim)) {
                return -1;
            }
            n = be32(img + pos);
            if (!within(pos + 4u, n, len)) {
                return -1;
            }
            *off = pos + 4u;
            *rlen = n;
            found = 1;                      /* a later reference wins (NewResource 1190:12EE) */
        }
    }
    return found;
}

/* ---- a caption (GetIndString 1100:078A) --------------------------------------------------------- */
int pbs_str_get(const uint8_t *res, uint32_t len, int16_t index, uint8_t out[256], uint32_t *n)
{
    int16_t count;
    uint32_t p = 2u;
    int16_t k;
    *n = 0u;
    if (index <= 0) {
        return 0;                           /* 1100:079E: the empty string */
    }
    if (res == NULL || len < 2u) {
        return -1;
    }
    count = (int16_t)(uint16_t)(((uint16_t)res[0] << 8) + res[1]);   /* 1100:07D4..07E9 */
    if (count < index) {
        return 0;                           /* 1100:07F3: the empty string */
    }
    for (k = (int16_t)(index - 1); k > 0; k--) {          /* 1100:0815..0838: skip index - 1 */
        if (p >= len) {
            return -1;
        }
        p += 1u + res[p];
        if (p > 0xFFFFu) {
            return -1;                      /* the far pointer would wrap (fp_add) */
        }
    }
    if (p >= len || !within(p + 1u, res[p], len)) {
        return -1;
    }
    *n = res[p];
    memcpy(out, res + p + 1u, *n);
    return 0;
}

/* ---- a picture: LoadGifPicture and PicDecompress on a machine of their own ------------------------- */
#ifndef CIV_NO_EDITION
#define DOSC_OWN_MEMORY 1
#include "../../recomp/dosc.h"

/* What a selector is here: a 64 KB tile of a 32-bit address, the blocks far apart so that a pointer that leaves one is
 * seen.  S_WORK holds the stack and the caller's variables. */
enum { S_WORK = 1, S_TABLES = 2, S_DATA = 4, S_DGROUP = 5, S_PIXELS = 0x1000, S_RES = 0x4000 };
enum { H_RES = 1, H_PIXELS, H_TABLES };                     /* global handles */
enum { AT_COLORS = 0x1000, AT_COUNT = 0x2000, AT_RECT = 0x2010, STACK_TOP = 0xFFF0 };
enum { HEAD = 6 };                                           /* the header, which LoadGifPicture changes in place */

typedef struct Dec {
    const uint8_t *res;                                     /* the resource */
    uint32_t len;
    uint8_t head[HEAD];
    uint8_t *px;                                            /* the raw-bits block */
    uint32_t px_size;
    uint32_t tables;                                        /* the size of PicDecompress's table block */
    int table_only, no_palette_device;                     /* the colour table's run ends before the decoding */
    int dec;                                                /* the first error, a PbsDecode; PBS_DEC_OK none */
    int ended;
    uint16_t colors_at, ncolors, w, h;
    uint8_t min_code;
    uint8_t work[0x10000], table[0x10000];
} Dec;

/*@RECOMP*/
static void refuse(Dec *d, int dec)
{
    if (d->dec == PBS_DEC_OK) {
        d->dec = dec;
    }
}

static inline uint32_t dosc_r8(const DosCpu *c, uint16_t seg, uint16_t off)
{
    Dec *d = (Dec *)c->ctx;
    uint32_t at;
    if (seg == S_WORK) {
        return d->work[off];
    }
    if (seg == S_TABLES && off < d->tables) {
        return d->table[off];
    }
    if (seg >= S_RES) {
        at = ((uint32_t)(seg - S_RES) << 16) | off;
        if (at < d->len) {
            return at < HEAD ? d->head[at] : d->res[at];
        }
        refuse(d, PBS_DEC_TRUNCATED);
        return 0u;
    }
    if (seg >= S_PIXELS) {
        at = ((uint32_t)(seg - S_PIXELS) << 16) | off;
        if (at < d->px_size) {
            return d->px[at];
        }
    }
    if (seg == S_DGROUP) {
        return off == FLAG_AT && d->no_palette_device ? 1u : 0u;
    }
    refuse(d, PBS_DEC_RANGE);
    return 0u;
}

static inline void dosc_w8(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v)
{
    Dec *d = (Dec *)c->ctx;
    if (seg == S_WORK) {
        d->work[off] = v;
        return;
    }
    if (seg == S_TABLES && off < d->tables) {
        d->table[off] = v;
        return;
    }
    if (seg == S_RES && off < HEAD) {
        d->head[off] = v;
        return;
    }
    if (seg >= S_PIXELS && seg < S_RES) {
        uint32_t at = ((uint32_t)(seg - S_PIXELS) << 16) | off;
        if (at < d->px_size) {
            d->px[at] = v;
            return;
        }
    }
    refuse(d, PBS_DEC_RANGE);
}

static inline uint32_t dosc_r16(const DosCpu *c, uint16_t seg, uint16_t off)
{
    if (seg == S_WORK && off != 0xFFFFu) {
        const uint8_t *p = ((const Dec *)c->ctx)->work + off;
        return p[0] | ((uint32_t)p[1] << 8);
    }
    return dosc_r8(c, seg, off) | (dosc_r8(c, seg, (uint16_t)(off + 1u)) << 8);
}

static inline void dosc_w16(DosCpu *c, uint16_t seg, uint16_t off, uint16_t v)
{
    dosc_w8(c, seg, off, (uint8_t)v);
    dosc_w8(c, seg, (uint16_t)(off + 1u), (uint8_t)(v >> 8));
}

static int pic_probe(DosCpu *c, Dec *d, uint32_t at)
{
    switch (at) {
    case 0x10B81250u:                       /* dx: the offset of the file's colours, di: their number */
        d->colors_at = c->dx;
        d->ncolors = c->di;
        return 0;
    case 0x10B8158Cu: {                     /* PicDecompress(stream, base, minimum code size, stride, w, h, pixels) */
        uint32_t stream = ((uint32_t)(uint16_t)(dosc_arg(c, DOSC_FAR, 1) - S_RES) << 16) | dosc_arg(c, DOSC_FAR, 0);
        uint32_t n;
        d->min_code = (uint8_t)dosc_arg(c, DOSC_FAR, 3);
        d->w = dosc_arg(c, DOSC_FAR, 5);
        d->h = dosc_arg(c, DOSC_FAR, 6);
        n = (uint32_t)d->w * (uint32_t)d->h;
        if (d->dec != PBS_DEC_OK || stream > d->len || d->min_code > 10u) {     /* above 10 the tables overflow */
            d->dec = PBS_DEC_HEADER;
        } else if (n == 0u || n > PBS_PIC_PIXELS_MAX) {
            d->dec = PBS_DEC_SIZE;
        } else {
            d->px = (uint8_t *)host_alloc(d->px_size);
            return 0;
        }
        return DOSC_WAIT;
    }
    case 0x10B81440u:                       /* PicDecompress's result */
        d->ended = 1;
        refuse(d, c->ax == 2u ? PBS_DEC_OK : c->ax == 1u ? PBS_DEC_CODE : PBS_DEC_PAST_END);
        return DOSC_WAIT;
    case 0x10B81944u:                       /* bx: the new entry in the prefixes, which end where the suffixes begin */
        if (c->bx >= dosc_r16(c, c->ss, (uint16_t)(c->bp + SUFFIX_AT))) {
            refuse(d, PBS_DEC_TABLE);
        }
        break;
    default:
        break;
    }
    return d->dec != PBS_DEC_OK ? DOSC_WAIT : 0;            /* a loop's head: no further after an error */
}

static int pic_hook(DosCpu *c, int kind, uint32_t v)
{
    Dec *d = (Dec *)c->ctx;
    unsigned pop = 0u;
    if (kind == DOSC_PROBE) {
        return d->table_only && v == 0x10B8158Cu ? DOSC_WAIT : pic_probe(c, d, v);
    }
    switch (v) {
    case 0x11900AEAu:                       /* GetResource */
        c->ax = H_RES;
        break;
    case 0xF001000Fu: {                     /* GlobalAlloc(flags, size): zero-filled */
        uint32_t n = ((uint32_t)dosc_arg(c, kind, 1) << 16) | dosc_arg(c, kind, 0);
        if (d->px_size == 0u) {
            d->px_size = n;
            c->ax = H_PIXELS;
        } else {
            d->tables = n < sizeof d->table ? n : (uint32_t)sizeof d->table;
            c->ax = H_TABLES;
        }
        pop = 6u;
        break;
    }
    case 0xF0010012u: {                     /* GlobalLock */
        uint16_t h = dosc_arg(c, kind, 0);
        c->dx = h == H_RES ? S_RES : h == H_PIXELS ? S_PIXELS : S_TABLES;
        c->ax = 0u;
        pop = 2u;
        break;
    }
    case 0xF0010011u:                       /* GlobalFree, GlobalUnlock */
    case 0xF0010013u:
        c->ax = 0u;
        pop = 2u;
        break;
    case 0xF0020048u:                       /* SetRect */
        pop = 12u;
        break;
    default:                                /* ReleaseResource, DebugTraceFunction, ShowErrorMessage */
        break;
    }
    dosc_ret(c, kind, pop);
    return 0;
}

/* LoadGifPicture(id, rect, base, &count, colours) on the resource d->res */
static void pic_run(Dec *d, uint8_t base)
{
    DosCpu c;
    memset(&c, 0, sizeof c);
    c.hook = pic_hook;
    c.ctx = d;
    c.ss = S_WORK;
    c.sp = STACK_TOP;
    c.ds = S_DATA;
    memcpy(d->head, d->res, d->len < HEAD ? d->len : HEAD);
    dosc_push(&c, S_WORK);
    dosc_push(&c, AT_COLORS);
    dosc_push(&c, S_WORK);
    dosc_push(&c, AT_COUNT);
    dosc_push(&c, base);
    dosc_push(&c, S_WORK);
    dosc_push(&c, AT_RECT);
    dosc_push(&c, PBS_PIC_FIRST);
    dosc_enter(&c, 0x10B8u, 0x11BCu, 1);
    (void)rc_pic(&c);
}

int pbs_cvpc_decode(const uint8_t *res, uint32_t len, uint8_t base, PbsPic *out)
{
    Dec *d;
    int dec;
    memset(out, 0, sizeof *out);
    if (res == NULL || len < HEAD) {
        return PBS_DEC_HEADER;
    }
    d = (Dec *)host_alloc(sizeof *d);
    d->res = res;
    d->len = len;
    pic_run(d, base);
    dec = d->dec != PBS_DEC_OK ? d->dec : d->ended ? PBS_DEC_OK : PBS_DEC_RANGE;
    if (dec == PBS_DEC_OK) {
        out->w = d->w;
        out->h = d->h;
        out->ncolors = d->ncolors;
        out->min_code = d->min_code;
        out->base = base;
        memcpy(out->rgb, res + d->colors_at, 3u * (size_t)d->ncolors);
        out->px = d->px;
        out->px_size = d->px_size;
    } else if (d->px != NULL) {
        host_free(d->px);
    }
    host_free(d);
    return dec;
}

void pbs_pic_color_table(const PbsPic *p, int palette_device, uint8_t out[1024])
{
    uint8_t res[HEAD + sizeof p->rgb];      /* the picture's resource as far as the colours */
    Dec *d = (Dec *)host_alloc(sizeof *d);
    memset(res, 0, HEAD);
    res[4] = p->min_code;
    res[5] = (uint8_t)(p->ncolors - 1u);
    memcpy(res + HEAD, p->rgb, sizeof p->rgb);
    d->res = res;
    d->len = (uint32_t)sizeof res;
    d->table_only = 1;
    d->no_palette_device = !palette_device;
    pic_run(d, p->base);
    memcpy(out, d->work + AT_COLORS, 1024u);
    host_free(d);
}
#else
int pbs_cvpc_decode(const uint8_t *res, uint32_t len, uint8_t base, PbsPic *out)
{
    (void)res;
    (void)len;
    (void)base;
    memset(out, 0, sizeof *out);
    return PBS_DEC_HEADER;
}

void pbs_pic_color_table(const PbsPic *p, int palette_device, uint8_t out[1024])
{
    (void)p;
    (void)palette_device;
    memset(out, 0, 1024u);
}
#endif

void pbs_pic_free(PbsPic *p)
{
    if (p != NULL && p->px != NULL) {
        host_free(p->px);
    }
    if (p != NULL) {
        memset(p, 0, sizeof *p);
    }
}

const char *pbs_decode_name(int dec)
{
    static const char *const names[] = {"ok", "header", "size", "truncated", "code", "past_end", "table",
                                        "range"};
    return dec >= 0 && dec <= PBS_DEC_RANGE ? names[dec] : "?";
}

const char *pbs_status_name(int status)
{
    static const char *const names[] = {"ok", "none", "read", "format", "missing", "decode"};
    return status >= 0 && status <= PBS_E_DECODE ? names[status] : "?";
}

/* ---- the store -------------------------------------------------------------------------------- */
static struct {
    char msg[200];
    PbsPic pics[PBS_PICS];
    int8_t pic_file[PBS_PICS];
    uint8_t *str;
    uint32_t str_len;
    int8_t str_file;
} g_s;
static int g_status = PBS_E_NONE;

/* message building without the C library's formatting (portable layers) */
static void msg_add(const char *s)
{
    size_t n = strlen(g_s.msg);
    size_t k = strlen(s);
    if (n + k >= sizeof g_s.msg) {
        k = sizeof g_s.msg - 1u - n;
    }
    memcpy(g_s.msg + n, s, k);
    g_s.msg[n + k] = '\0';
}

static void msg_num(uint32_t v)
{
    char b[12];
    int i = 11;
    b[i] = '\0';
    do {
        b[--i] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && i > 0);
    msg_add(b + i);
}

static int fail(int status, const char *file, const char *what, int16_t id, const char *why)
{
    pbs_assets_close();
    g_status = status;
    g_s.msg[0] = '\0';
    msg_add("The Windows Birth pictures cannot be used: ");
    msg_add(file);
    msg_add(" ");
    msg_add(what);
    if (id != 0) {
        msg_add(" ");
        msg_num((uint32_t)(uint16_t)id);
    }
    msg_add(" (");
    msg_add(why);
    msg_add(").");
    return status;
}

int pbs_assets_open(void)
{
    static const char *const names[PBS_RSC_FILES] = {"CivData0.rsc", "CivData1.rsc", "CivData2.rsc",
                                                      "CivData3.rsc", "CivData4.rsc"};
    int f, i;
    pbs_assets_close();
    for (i = 0; i < PBS_PICS; i++) {
        g_s.pic_file[i] = -1;
    }
    g_s.str_file = -1;
    /* the last file opened that has a resource wins: look from the last file back */
    for (f = PBS_RSC_FILES - 1; f >= 0; f--) {
        uint32_t size = 0u, got = 0u, off = 0u, n = 0u;
        uint8_t *buf;
        int r = host_data_read(names[f], NULL, 0u, &size);
        if (r == HOST_DATA_MISSING) {
            continue;                       /* OpenResFile skips a file it cannot open (1190:0023) */
        }
        if (r != HOST_DATA_SIZE && !(r == HOST_DATA_OK && size == 0u)) {
            return fail(PBS_E_READ, names[f], "file", 0, "unreadable");
        }
        buf = (uint8_t *)host_alloc(size != 0u ? size : 1u);
        if (size != 0u && (host_data_read(names[f], buf, size, &got) != HOST_DATA_OK || got != size)) {
            host_free(buf);
            return fail(PBS_E_READ, names[f], "file", 0, "unreadable");
        }
        for (i = 0; i < PBS_PICS; i++) {
            int16_t id = (int16_t)(PBS_PIC_FIRST + i);
            int k, dec;
            if (g_s.pic_file[i] >= 0) {
                continue;
            }
            k = pbs_rsc_find(buf, size, "CvPc", id, &off, &n);
            if (k < 0) {
                host_free(buf);
                return fail(PBS_E_FORMAT, names[f], "resource map", 0, "malformed");
            }
            if (k == 0) {
                continue;
            }
            dec = pbs_cvpc_decode(buf + off, n, 0u, &g_s.pics[i]);
            if (dec != PBS_DEC_OK) {
                host_free(buf);
                return fail(PBS_E_DECODE, names[f], "picture CvPc", id, pbs_decode_name(dec));
            }
            g_s.pics[i].id = id;
            g_s.pic_file[i] = (int8_t)f;
        }
        if (g_s.str_file < 0) {
            int k = pbs_rsc_find(buf, size, "STR#", PBS_STR_LIST, &off, &n);
            if (k < 0) {
                host_free(buf);
                return fail(PBS_E_FORMAT, names[f], "resource map", 0, "malformed");
            }
            if (k == 1) {
                g_s.str = (uint8_t *)host_alloc(n != 0u ? n : 1u);
                memcpy(g_s.str, buf + off, n);
                g_s.str_len = n;
                g_s.str_file = (int8_t)f;
            }
        }
        host_free(buf);
    }
    for (i = 0; i < PBS_PICS; i++) {
        if (g_s.pic_file[i] < 0) {
            return fail(PBS_E_MISSING, "CivData0..4.rsc", "picture CvPc", (int16_t)(PBS_PIC_FIRST + i),
                        "not found");
        }
    }
    if (g_s.str_file < 0) {
        return fail(PBS_E_MISSING, "CivData0..4.rsc", "caption list STR#", PBS_STR_LIST, "not found");
    }
    g_status = PBS_OK;
    g_s.msg[0] = '\0';
    return PBS_OK;
}

int pbs_assets_status(void)
{
    return g_status;
}

const char *pbs_assets_message(void)
{
    return g_s.msg;
}

void pbs_assets_close(void)
{
    int i;
    for (i = 0; i < PBS_PICS; i++) {
        pbs_pic_free(&g_s.pics[i]);
        g_s.pic_file[i] = -1;
    }
    if (g_s.str != NULL) {
        host_free(g_s.str);
    }
    g_s.str = NULL;
    g_s.str_len = 0u;
    g_s.str_file = -1;
    g_status = PBS_E_NONE;
    g_s.msg[0] = '\0';
}

const PbsPic *pbs_pic(int16_t id)
{
    int i = (int)id - PBS_PIC_FIRST;
    if (g_status != PBS_OK || i < 0 || i >= PBS_PICS) {
        return NULL;
    }
    return &g_s.pics[i];
}

int pbs_assets_file_of(int16_t id)
{
    int i = (int)id - PBS_PIC_FIRST;
    if (g_status != PBS_OK) {
        return -1;
    }
    if (id == PBS_STR_LIST) {
        return g_s.str_file;
    }
    return i >= 0 && i < PBS_PICS ? g_s.pic_file[i] : -1;
}

int pbs_text(int16_t index, const uint8_t **s, uint32_t *n)
{
    static uint8_t buf[256];
    if (g_status != PBS_OK) {
        *s = NULL;
        *n = 0u;
        return -1;
    }
    if (pbs_str_get(g_s.str, g_s.str_len, index, buf, n) != 0) {
        *s = NULL;
        *n = 0u;
        return -1;
    }
    *s = buf;
    return 0;
}

uint16_t pbs_text_count(void)
{
    if (g_status != PBS_OK || g_s.str_len < 2u) {
        return 0u;
    }
    return be16(g_s.str);
}
