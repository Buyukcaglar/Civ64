/*
 * pdos_birth.c - the DOS Birth program (pdos_birth.h), run by the timeline engine (pdos_tl.h).
 *
 * What Birth does, and when, is the program's own code: overlay 7's step function O7:17CF..1BE2 with the presentation parts
 * of its caller O7:0012 and the transition R:01A8:0533..087B, recompiled by editions16.py (pdos_tlrc.h says how a run goes
 * from one wait to the next).  This file holds what stands around it: the program's calls as civ64's primitives, the
 * store's pictures and STORY.TXT, the caller's loop as a schedule of the next call that does anything, the sync marks, the
 * step log, and the functions of pdos_birth.h and pdos_bsync.h.
 *
 * Pure presentation: no emulation, no clock source, no generator.  Portable C.
 */
#include <stdint.h>
#include <string.h>

#include "pdos_assets.h"
#include "pdos_birth.h"
#include "pdos_bsync.h"
#include "pdos_common.h"
#include "pdos_draw.h"
#include "pdos_exe.h"
#include "pdos_glyph.h"
#include "pdos_pal.h"
#include "pdos_seq.h"
#include "pdos_tables.h"
#include "pdos_tl.h"
#include "../../recomp/editions/pdos_tlrc.h"

#ifdef CIV_NO_EDITION
static int rc_birth(DosCpu *c)
{
    return dosc_lost(c);
}
static int rc_birth_post(DosCpu *c)
{
    return dosc_lost(c);
}
#endif
/*@RECOMP*/

/* the context of a Birth bound without one */
static PdosBirthCtx g_default_ctx;

/* Two DGROUP ranges without a registry row, read at run time from the program image (pdos_tables.h; no
 * DOS byte is held): the step function's words DGROUP:3B62..3B69 as the file initialises them (TIMING 5.5
 * "initial values DOS file": state, next picture, cycle offset, slots), and the string DGROUP:3B28 that
 * O7:1843 draws (SCENES 8.4).  The address is DGROUP's paragraph (PDOS_DGROUP_SEG, as the registry's
 * TITLE_MENU row) plus the offset. */
static const PdosTableDesc g_init_desc = {
    PDOS_SP_ROOT, 0u, PDOS_TK_U16, PDOS_TS_NONE, PDOS_DGROUP_SEG, 0x3B62u, 4u, 2u, 0u, PDOS_TF_WRITTEN,
    0u, 0u, "BIRTH_STATE", "O7:17DD, O7:1925, O7:1AA3, O7:1A11"};
static const PdosTableDesc g_building_desc = {
    PDOS_SP_ROOT, 0u, PDOS_TK_STR, PDOS_TS_NONE, PDOS_DGROUP_SEG, 0x3B28u, 1u, 1u, 64u, 0u,
    0u, 0u, "BIRTH_BUILDING", "O7:1843"};

static PdosBirthCtx *ctx_of(PdosTl *tl)
{
    return tl->ctx != NULL ? (PdosBirthCtx *)tl->ctx : &g_default_ctx;
}

/* ---- extension BS3 (begin): the sync marks of the Birth synchronisation (pdos_bsync.h) -------------------- */
/* the mark `phase` with its picture or line k at the current frame; `fade`: its length is the wait the
 * program has just set (a fade's frames, the session's first fade one more, M4) */
static void bs_mark(PdosTl *tl, int phase, int k, int fade)
{
    PdosBirthVars *v = &tl->v.birth;
    v->bs_phase = phase;
    v->bs_k = k;
    v->bs_start = tl->frame;
    v->bs_len = (fade && tl->wait_until != PDOS_NONE && tl->wait_until >= tl->frame) ? tl->wait_until - tl->frame
                                                                                      : 0u;
}
/* ---- extension BS3 (end) ------------------------------------------------------------------------------------- */

/* ---- the data (the store at run time) ------------------------------------------------------------------------- */
/* a picture into a page with or without its palette, or the palette only.  A picture the store does not give as 320 x 200
 * leaves the page as it is (PDOS_DIAG_FILE). */
static void load_pic(PdosMach *m, int page, int file_id, int pixels, int palette)
{
    const PdosPic *pic = file_id >= 0 ? pdos_pic(file_id) : NULL;
    if (pic == NULL) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return;
    }
    (void)pdos_load_pic(m, page, pic, pixels, palette);
}

/* O7:19DB..19F2: "birth0.pic" (DGROUP:3B53) with its digit (byte 5) advanced by n; the .PAL of O7:1A6B
 * replaces the extension from byte 7 (DGROUP:3B5E).  The store's ids of BIRTH0..8 are consecutive. */
static int birth_file(int n, int pal)
{
    if (n < 0 || n > 8) {
        return -1;                                  /* a name DOS would not find */
    }
    return (pal ? (int)PDOS_F_BIRTH0_PAL : (int)PDOS_F_BIRTH0_PIC) + n;
}

/* a DGROUP range of a local descriptor; NULL (PDOS_DIAG_TABLE) when the image does not give it */
static const uint8_t *dgroup(const PdosTableDesc *d, uint32_t *len)
{
    const PdosImage *img = pdos_assets_image();
    const uint8_t *p = NULL;
    const char *why = "";
    *len = 0u;
    if (img == NULL || !pdos_table_resolve(d, img, &p, len, &why)) {
        pdos_diag_note(PDOS_DIAG_TABLE);
        return NULL;
    }
    return p;
}

typedef struct Run {
    TlRc b;                          /* first: a hook's context is either */
    PdosBirthVars *v;
    uint8_t opened;                  /* STORY.TXT was opened in this call, the step not logged yet */
} Run;

/* the step function's frame: [bp-18h] fscanf's result; DGROUP */
#define D_RD ((uint16_t)(TLRC_BP - 0x18u))
#define D_STATE 0x3B62u
#define D_PIC 0x3B64u
#define D_CYC 0x3B66u
#define D_SLOTS 0x3B68u
#define D_NOW 0x6800u
#define D_LINES 0x6802u
#define D_STREAM 0x6804u
#define D_DUE 0x6806u
#define D_WORLD 0x67FCu
#define D_TABLES 0x6416u             /* the segment of the cycle groups, at 0, and of the schedule */
#define D_SCHEDULE 0x83u
#define D_EARTH 0xD76Au
#define D_VGA 0xD762u
#define D_TEXTURE 0x2F98u
#define D_TEXT 0xBA06u
#define D_BUILDING 0x3B28u
#define D_EMPTY 0x3B4Bu
#define D_OVL 0x2374u
#define D_ROOT 0x01A8u
#define D_SP (-0x1A)

/* BA06h as the program leaves it: a STORY.TXT record, the empty string, the last fade's target (its 768 bytes lie there),
 * or the first word of the picture decoder's dictionary */
static void put_text(Run *r)
{
    static const uint8_t dict[2] = {0xFFu, 0xFFu};
    PdosBirthVars *v = r->v;
    const uint8_t *p = NULL;
    uint32_t n = 0u;
    if (v->text >= 0) {
        p = pdos_text_line(PDOS_F_STORY_TXT, (uint32_t)v->text, &n);
    } else if (v->text == PDOS_BIRTH_TEXT_FADE) {
        p = &r->b.tl->ses->fade_target.v[0][0];
        n = 255u;
    } else if (v->text == PDOS_BIRTH_TEXT_DICT) {
        p = dict;
        n = 2u;
    }
    n = p == NULL ? 0u : n > 255u ? 255u : n;
    if (n != 0u) {
        tlrc_put(&r->b, D_TEXT, p, n);
    }
    dosc_w8(&r->b.c, PDOS_RC_TL, (uint16_t)(D_TEXT + n), 0u);
}

static uint32_t text_len(const Run *r)
{
    uint8_t buf[256];
    return (uint32_t)strlen((const char *)tlrc_str(&r->b, D_TEXT, buf));
}

/* R:0000:033A / 60 (O7:1820..1829: cwd; idiv cx): the frame counter is a word counted since its last
 * clear, divided with the sign */
static int16_t blink_q(uint32_t frame, uint32_t fc)
{
    int16_t f = (int16_t)(uint16_t)((frame - fc) & 0xFFFFu);
    return (int16_t)(f / PDOS_BIRTH_BLINK);
}

/* the next frame at which the quotient changes (a redraw in the other colour, or the same at the 16-bit
 * wrap): at most 119 frames ahead (the quotient 0 spans -59..59) */
static uint32_t blink_next(const PdosTl *tl)
{
    uint32_t fc = tl->v.birth.fc;
    int16_t q = blink_q(tl->frame, fc);
    uint32_t k;
    for (k = 1u; k < 2u * PDOS_BIRTH_BLINK; k++) {
        if (blink_q(tl->frame + k, fc) != q) {
            break;
        }
    }
    return tl->frame + k;
}

/* ---- the program's calls ----------------------------------------------------------------------------------------- */
static int birth_wait(PdosTl *tl, uint16_t pc)
{
    tl->pc = pc;
    return 1;
}

static void birth_probe(Run *r, uint16_t at)
{
    PdosTl *tl = r->b.tl;
    PdosBirthVars *v = r->v;
    switch (at) {
    case 0x17F8u:
        pdos_tl_step(tl, "state", "O7:17F4", tlrc_s(&r->b, D_STATE));
        break;
    case 0x18A1u:
        if (r->opened) {
            r->opened = 0u;
            pdos_tl_step(tl, "open", "O7:1861", 0);
        }
        break;
    case 0x18C4u:
        pdos_tl_step(tl, "event", "O7:18C4", tlrc_s(&r->b, D_LINES));
        break;
    case 0x19D8u:
        pdos_tl_step(tl, "text_line", "O7:19D4", tlrc_s(&r->b, D_LINES));
        break;
    case 0x19F5u:                                   /* the next picture's number was advanced: this one's */
        v->picno = tlrc_s(&r->b, D_PIC) - 1;
        pdos_tl_step(tl, "picture", "O7:19DB", v->picno);
        break;
    case 0x1BB8u:
        v->f_end = tl->frame;
        pdos_tl_step(tl, "story_end", "O7:1BB8", tlrc_s(&r->b, D_RD));
        break;
    default:
        break;
    }
}

/* R:0182:00B3: the line or the BUILDING string, centred */
static void birth_text(Run *r, uint16_t ret, uint16_t s, int16_t cx, int16_t y, uint16_t colour)
{
    PdosTl *tl = r->b.tl;
    PdosBirthVars *v = r->v;
    uint8_t buf[256];
    if (s == D_BUILDING) {
        uint32_t len = 0u;
        const uint8_t *b = pdos_birth_building(&len);
        if (b != NULL) {
            pdos_text_centred(tl->m->cur, b, cx, y, colour);
        }
        v->bld = 1;
        pdos_tl_step(tl, "building", "O7:1847", colour);
        return;
    }
    pdos_text_centred(tl->m->cur, tlrc_str(&r->b, s, buf), cx, y, colour);
    pdos_tl_step(tl, ret == 0x18E4u ? "dim" : "text", ret == 0x18E4u ? "O7:18DF" : ret == 0x1970u ? "O7:196B" : "O7:198C",
                 colour);
    if (ret == 0x1970u && text_len(r) > PDOS_BIRTH_MARKER_MAX) {    /* a text line, not a picture's marker */
        bs_mark(tl, PDOS_BS_TEXT, tlrc_s(&r->b, D_LINES) + 1, 0);
    }
}

static int birth_hook(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    PdosTl *tl = r->b.tl;
    PdosBirthVars *v = r->v;
    int step_code = c->cs == D_OVL;                 /* else the root's transition */
    uint16_t ret = c->ip;
    PdosDac dac;
    tlrc_sync(&r->b);
    if (kind == DOSC_PROBE) {
        birth_probe(r, (uint16_t)value);
        return 0;
    }
    if (kind == DOSC_NEAR) {                        /* push cs, call near: far routines of the root */
        if (ret == 0x0878u) {
            pdos_tl_step(tl, "pointer", "R:01A8:0875", 0);
        }
        dosc_ret(c, DOSC_FAR, 0u);
        return 0;
    }
    if (kind != DOSC_FAR) {
        return 0;
    }
    if (tlrc_dos(&r->b, c, kind, value)) {
        if (!step_code) {
            return 0;
        }
        switch (ret) {
        case 0x05CBu: pdos_tl_step(tl, "post", "O7:05C6", 0); break;
        case 0x181Bu: pdos_tl_step(tl, "building_clear", "O7:1816", 0); break;
        case 0x194Fu:
            pdos_tl_step(tl, "strip", "O7:194A", 0);
            if (v->bs_phase == PDOS_BS_TEXT) {
                bs_mark(tl, PDOS_BS_CLEAR, v->bs_k, 0);     /* extension BS3: text line j cleared */
            }
            break;
        case 0x1A5Eu:
            v->shown = 1;                           /* extension UX5b: a Birth picture on page 0 (VGA: the DAC black) */
            pdos_tl_step(tl, "show_picture", "O7:1A59", v->picno);
            if (tl->m->vga == 0u) {
                bs_mark(tl, PDOS_BS_PIC, v->picno, 0);      /* extension BS3: shown without a fade */
            }
            break;
        default: break;
        }
        return 0;
    }
#define A(i) dosc_arg(c, kind, i)
    memset(&dac, 0, sizeof dac);
    switch (value) {
    case 0x20452098u:                               /* kbhit; no key is ever read */
        c->ax = pdos_tl_kbhit(tl) ? 1u : 0u;
        if (ret == 0x17E9u && c->ax == 0u && v->bs_phase != PDOS_BS_BUILDING) {
            bs_mark(tl, PDOS_BS_BUILDING, 0, 0);    /* extension BS3: after the story, the world running */
        }
        if (ret == 0x1917u && c->ax != 0u && tlrc_get(&r->b, D_WORLD) != 0u) {
            pdos_tl_step(tl, "skip", "O7:1912", 0);
        }
        break;
    case 0x0000033Au:                               /* the frame counter since its last clear */
        c->ax = (uint16_t)((tl->frame - v->fc) & 0xFFFFu);
        break;
    case 0x0000033Eu:
        v->fc = tl->frame;
        break;
    case 0x00000A4Eu:
        c->ax = (uint16_t)(pdos_tl_tick(tl) & 0xFFFFu);
        break;
    case 0x018200B3u:
        birth_text(r, ret, A(0), (int16_t)A(1), (int16_t)A(2), A(3));
        break;
    case 0x20450698u:                               /* fopen: STORY.TXT from its start */
        v->stream = 0;
        r->opened = 1u;
        c->ax = 1u;
        break;
    case 0x2045059Cu:
        v->stream = -1;
        break;
    case 0x204508B6u:                               /* fscanf of one line; the end of the file, or a closed stream: -1 */
        if (v->stream >= 0 && (uint32_t)v->stream < pdos_text_count(PDOS_F_STORY_TXT)) {
            v->text = v->stream;
            v->stream++;
            put_text(r);
            c->ax = 1u;
            pdos_tl_step(tl, "line", "O7:18FF", v->stream);
        } else {
            c->ax = 0xFFFFu;
            pdos_tl_step(tl, "line", "O7:18FF", 0);
        }
        break;
    case 0x20451E62u:                               /* strcpy: the picture's names are known by its number */
        if (A(1) == D_EMPTY) {
            v->text = PDOS_BIRTH_TEXT_EMPTY;
            put_text(r);
        }
        break;
    case 0x1DC4007Cu: {                             /* clamp(v, lo, hi), signed */
        int16_t t = (int16_t)A(0);
        if (t < (int16_t)A(1)) {
            t = (int16_t)A(1);
        }
        if (t > (int16_t)A(2)) {
            t = (int16_t)A(2);
        }
        c->ax = (uint16_t)t;
        pdos_tl_step(tl, "due", "O7:1B5D", t);
        break;
    }
    case 0x01820134u: {                             /* wait(n) clears the frame counter first */
        int32_t n = (int16_t)A(0);
        v->fc = tl->frame;
        pdos_tl_wait_frames(tl, n, tlrc_here(&r->b, c));
        return birth_wait(tl, ret == 0x18F0u   ? (uint16_t)PDOS_BIRTH_PC_O7_18F3
                              : ret == 0x195Bu ? (uint16_t)PDOS_BIRTH_PC_O7_195E
                              : ret == 0x197Cu ? (uint16_t)PDOS_BIRTH_PC_O7_197F : (uint16_t)PDOS_BIRTH_PC_O7_1B7C);
    }
    case 0x1FA10220u:                               /* EARTH's map, read on page 1 by the generation */
        load_pic(tl->m, (int16_t)A(0), PDOS_F_MAP_PIC, 1, 1);
        break;
    case 0x1FA10254u:
        load_pic(tl->m, (int16_t)A(0), step_code ? birth_file(v->picno, 0) : (int)PDOS_F_SP299_PIC, 1, 0);
        if (step_code) {
            v->text = PDOS_BIRTH_TEXT_DICT;         /* on VGA the fade's target replaces it at once */
            put_text(r);
        }
        break;
    case 0x1FA1026Cu:
        load_pic(tl->m, 0, PDOS_F_SP257_PIC, 0, 1);
        pdos_tl_step(tl, "post_clear", "R:01A8:085B", 0);
        break;
    case 0x1FA10288u: {                             /* the picture's .PAL into the program's memory */
        int id = birth_file(v->picno, 1);
        const PdosPic *pal = id >= 0 ? pdos_pic(id) : NULL;
        if (pal != NULL) {
            pdos_dac_from_m0(&dac, pal);
        } else {
            pdos_diag_note(PDOS_DIAG_FILE);
        }
        tlrc_put(&r->b, A(1), &dac.v[0][0], (uint32_t)sizeof dac.v);
        break;
    }
    case 0x000004D4u:                               /* the fade to one colour, black in both calls */
        v->text = PDOS_BIRTH_TEXT_FADE;
        pdos_tl_fade(tl, &dac, (int16_t)A(0), tlrc_here(&r->b, c));
        if (!step_code) {
            bs_mark(tl, PDOS_BS_POST_FADE, 0, 1);   /* extension BS3 */
        } else if (v->picno >= 2) {
            bs_mark(tl, PDOS_BS_FADE_OUT, v->picno, 1);     /* extension BS3 (picture 1's: PRE stays) */
        }
        return birth_wait(tl, step_code ? (uint16_t)PDOS_BIRTH_PC_O7_1A41 : (uint16_t)PDOS_BIRTH_PC_R_01A8_0848);
    case 0x000004AAu: {
        uint16_t i;
        for (i = 0; i < 768u; i++) {
            dac.v[i / 3u][i % 3u] = (uint8_t)dosc_r8(c, PDOS_RC_TL, (uint16_t)(A(1) + i));
        }
        v->text = PDOS_BIRTH_TEXT_FADE;
        pdos_tl_fade(tl, &dac, (int16_t)A(0), "O7:1A93");
        bs_mark(tl, PDOS_BS_FADE_IN, v->picno, 1);  /* extension BS3 */
        return birth_wait(tl, PDOS_BIRTH_PC_O7_1A9B);
    }
    default:
        break;                                      /* nothing to see */
    }
#undef A
    dosc_ret(c, kind, 0u);
    return 0;
}

/* the machine with the timeline's words */
static void load_vars(Run *r, PdosTl *tl)
{
    static const uint16_t pages[3] = {0x19D4u, 0x19E8u, 0u};
    PdosBirthVars *v = &tl->v.birth;
    uint32_t n = 0u;
    const uint8_t *t;
    memset(r, 0, sizeof *r);
    r->v = v;
    r->b.unit = "O7";
    r->b.seg = D_OVL;
    tlrc_begin(&r->b, tl, birth_hook, r, 0x00AAu, pages, 0xFFFFu);
    tlrc_set(&r->b, D_STATE, v->state);
    tlrc_set(&r->b, D_PIC, v->pic);
    tlrc_set(&r->b, D_CYC, v->cyc);
    tlrc_set(&r->b, D_SLOTS, v->slots);
    tlrc_set(&r->b, D_NOW, v->now);
    tlrc_set(&r->b, D_LINES, v->lines);
    tlrc_set(&r->b, D_STREAM, 1);
    tlrc_set(&r->b, D_DUE, v->due);
    tlrc_set(&r->b, D_RD, v->rd);
    tlrc_set(&r->b, D_WORLD, ctx_of(tl)->world_done);
    tlrc_set(&r->b, D_EARTH, ctx_of(tl)->earth);
    tlrc_set(&r->b, D_VGA, tl->m->vga);
    tlrc_set(&r->b, D_TEXTURE, tl->m->box_texture);
    tlrc_set(&r->b, D_TABLES, (int32_t)PDOS_RC_TLT);
    memset(r->b.c.mem + ((size_t)PDOS_RC_TLT << 4), 0, 0x200u);
    t = pdos_table(PDOS_T_BIRTH_CYCLE, &n);
    if (t != NULL) {
        memcpy(r->b.c.mem + ((size_t)PDOS_RC_TLT << 4), t, n < D_SCHEDULE ? n : D_SCHEDULE);
    }
    t = pdos_table(PDOS_T_BIRTH_SCHEDULE, &n);
    if (t != NULL) {
        memcpy(r->b.c.mem + ((size_t)PDOS_RC_TLT << 4) + D_SCHEDULE, t, n < 0x100u ? n : 0x100u);
    }
    put_text(r);
}

static void keep_vars(Run *r)
{
    PdosBirthVars *v = r->v;
    v->state = tlrc_s(&r->b, D_STATE);
    v->pic = tlrc_s(&r->b, D_PIC);
    v->cyc = tlrc_get(&r->b, D_CYC);
    v->slots = tlrc_s(&r->b, D_SLOTS);
    v->now = tlrc_s(&r->b, D_NOW);
    v->lines = tlrc_s(&r->b, D_LINES);
    v->due = tlrc_s(&r->b, D_DUE);
    v->rd = tlrc_s(&r->b, D_RD);
    r->b.tl->m->box_texture = (uint8_t)tlrc_get(&r->b, D_TEXTURE);
}

/* ---- the step function and its caller -------------------------------------------------------------------------- */
static int post_begin(PdosTl *tl);

/* the hand-over to the setup page */
static int at_setup(PdosTl *tl)
{
    tl->pc = PDOS_BIRTH_PC_SETUP;
    tl->v.birth.f_setup = tl->frame;
    bs_mark(tl, PDOS_BS_SETUP, 0, 0);               /* extension BS3 */
    pdos_tl_step(tl, "setup", "R:01A8:087C", 0);
    return 0;
}

/* no edition, or an address the recompiled code does not know: the setup at once */
static int lost(PdosTl *tl)
{
    pdos_diag_note(PDOS_DIAG_SEQ);
    tl->v.birth.post = 1;
    return at_setup(tl);
}

/* O7:17CF from its entry or from behind a wait: 1 when it has set a wait, 0 when the call returned (v->ret holds AX), -1
 * when the program is not there */
static int step(PdosTl *tl, uint16_t ip, int sp)
{
    Run r;
    int k;
    if (sp == TLRC_ENTRY) {
        tl->v.birth.bld = 0;
    }
    load_vars(&r, tl);
    k = tlrc_run(&r.b, rc_birth, D_OVL, ip, sp);
    keep_vars(&r);
    if (k == DOSC_WAIT) {
        return 1;
    }
    tl->v.birth.ret = (int16_t)r.b.c.ax;
    return k == DOSC_DONE ? 0 : -1;
}

/* After a return of the step function: DOS calls it again at once (the generation's loops, or O7:05A0
 * once 67FC = 1).  A return of 0 with the world done ends the O7:05A0 loop; a return of 1 means the next
 * call that does anything is the one at the due tick (no key is ever consumed, so the event path's test
 * does not change before it); a BUILDING call is drawn again at the next quotient change, at a key (the
 * event path) or at the world flag (pdos_tl_wake).  At most four calls run at one instant (states 2..5). */
static int calls(PdosTl *tl)
{
    PdosBirthVars *v = &tl->v.birth;
    int n;
    int k;
    for (n = 0; n < 8; n++) {
        if (v->ret == 0 && ctx_of(tl)->world_done) {
            pdos_tl_step(tl, "birth_end", "O7:05A4", v->state);   /* or ax, ax; jne: the loop ends */
            return post_begin(tl);
        }
        if (v->ret != 0) {
            tl->pc = PDOS_BIRTH_PC_O7_17CF;
            if (v->lines != 0) {
                pdos_tl_wait_due(tl, v->due, "O7:18B0");
            } else if (v->now >= v->due) {          /* O7:18A1: "now" stays DGROUP:6800 before a text line */
                pdos_tl_wait_due(tl, 0, "O7:18B0");
            } else {
                pdos_tl_hold(tl, "O7:18B0");        /* never due (not with STORY.TXT; a wake calls again) */
            }
            return 1;
        }
        if (v->bld && !pdos_tl_kbhit(tl)) {
            tl->pc = PDOS_BIRTH_PC_O7_17E4;
            pdos_tl_wait_frame_or_key(tl, blink_next(tl), "O7:17E4");
            pdos_tl_wakeable(tl);
            return 1;
        }
        k = step(tl, 0x17CFu, TLRC_ENTRY);
        if (k != 0) {
            return k > 0 ? 1 : lost(tl);
        }
    }
    pdos_diag_note(PDOS_DIAG_SEQ);                  /* not reached: a runaway program */
    return 0;
}

/* O7:05A8..05D3, then R:01A8:0533..0840 and, on EGA without the fade, on to the setup.  R:01A8:0810 is a call of an overlay
 * without visible output. */
static int post_run(PdosTl *tl, uint16_t ip)
{
    Run r;
    int k;
    load_vars(&r, tl);
    k = tlrc_run(&r.b, rc_birth_post, D_ROOT, ip, -0x10);
    if (k == DOSC_STOP) {
        k = tlrc_run(&r.b, rc_birth_post, D_ROOT, 0x0815u, -0x10);
    }
    tl->m->box_texture = (uint8_t)tlrc_get(&r.b, D_TEXTURE);
    return k == DOSC_WAIT ? 1 : k == DOSC_DONE ? at_setup(tl) : lost(tl);
}

static int post_begin(PdosTl *tl)
{
    Run r;
    tl->v.birth.post = 1;
    load_vars(&r, tl);
    if (tlrc_run(&r.b, rc_birth, D_OVL, 0x05A8u, -0x12) != DOSC_DONE) {
        return lost(tl);
    }
    return post_run(tl, 0x0533u);
}

/* O7:0012..0055 at t0, with the step function's words as the file holds them */
static int prepare(PdosTl *tl)
{
    PdosBirthVars *v = &tl->v.birth;
    PdosBirthCtx *c = ctx_of(tl);
    uint32_t len = 0u;
    const uint8_t *w = dgroup(&g_init_desc, &len);
    Run r;
    memset(v, 0, sizeof *v);
    v->pic = 1;                                     /* when the image gives none */
    if (w != NULL && len >= 8u) {
        v->state = (int32_t)(int16_t)pdos_le16(w);
        v->pic = (int32_t)(int16_t)pdos_le16(w + 2);
        v->cyc = (int32_t)(uint16_t)pdos_le16(w + 4);
        v->slots = (int32_t)(int16_t)pdos_le16(w + 6);
    }
    v->stream = -1;
    v->text = PDOS_BIRTH_TEXT_EMPTY;
    v->fc = tl->frame;
    v->ret = 1;
    v->f_end = PDOS_NONE;
    v->f_setup = PDOS_NONE;
    bs_mark(tl, PDOS_BS_PRE, 0, 0);                 /* extension BS3 */
    load_vars(&r, tl);
    if (tlrc_run(&r.b, rc_birth, D_OVL, 0x0012u, TLRC_ENTRY) != DOSC_STOP) {
        return 0;
    }
    pdos_tl_step(tl, "prepare", "O7:0012", c->earth);
    return 1;
}

int pdos_birth_prog(PdosTl *tl)
{
    PdosBirthVars *v = &tl->v.birth;
    uint16_t ip;
    int k;
    switch (tl->pc) {
    case PDOS_BIRTH_PC_START:
        if (tl->seq == PDOS_SEQ_FX_FADE) {          /* C.8.8: the post-Birth transition alone */
            v->f_end = PDOS_NONE;
            v->f_setup = PDOS_NONE;
            v->ret = 0;
            tl->m->cur->s = &tl->m->page[1];        /* the abandoned call taken as returned */
            pdos_tl_step(tl, "birth_end", "O7:05A4", 0);
            return post_begin(tl);
        }
        if (!prepare(tl)) {
            return lost(tl);
        }
        ip = 0x17CFu;
        break;
    case PDOS_BIRTH_PC_O7_17CF:
    case PDOS_BIRTH_PC_O7_17E4: ip = 0x17CFu; break;        /* the next call */
    case PDOS_BIRTH_PC_O7_18F3: ip = 0x18F3u; break;
    case PDOS_BIRTH_PC_O7_195E: ip = 0x195Eu; break;
    case PDOS_BIRTH_PC_O7_197F: ip = 0x197Fu; break;
    case PDOS_BIRTH_PC_O7_1A41: ip = 0x1A41u; break;
    case PDOS_BIRTH_PC_O7_1A9B:
        bs_mark(tl, PDOS_BS_PIC, v->picno, 0);      /* extension BS3: the fade-in's end */
        ip = 0x1A9Bu;
        break;
    case PDOS_BIRTH_PC_O7_1B7C: ip = 0x1B7Cu; break;
    case PDOS_BIRTH_PC_R_01A8_0848:
        return post_run(tl, 0x0848u);
    default:
        pdos_diag_note(PDOS_DIAG_SEQ);              /* PDOS_BIRTH_PC_SETUP or a bad label: nothing to run */
        return 0;
    }
    k = step(tl, ip, ip == 0x17CFu ? TLRC_ENTRY : D_SP);
    return k > 0 ? 1 : k == 0 ? calls(tl) : lost(tl);
}

/* ---- set-up ----------------------------------------------------------------------------------------------- */
const uint8_t *pdos_birth_building(uint32_t *len)
{
    return dgroup(&g_building_desc, len);
}

void pdos_birth_bind(PdosTl *tl, PdosMach *m, PdosTlSession *ses, PdosBirthCtx *ctx)
{
    pdos_tl_bind(tl, m != NULL && m->p98 != 0u ? pdos_birth_p98_prog : pdos_birth_prog, m, ses,
                 ctx != NULL ? ctx : &g_default_ctx);
}

/* either program (OPT-GFX-PC98-03) */
static int is_birth(const PdosTl *tl)
{
    return tl->prog == pdos_birth_prog || tl->prog == pdos_birth_p98_prog;
}

void pdos_birth_start(PdosTl *tl, uint64_t t0_us)
{
    pdos_tl_start(tl, PDOS_SEQ_BIRTH, t0_us);
}

void pdos_birth_post_start(PdosTl *tl, uint64_t t0_us)
{
    pdos_tl_start(tl, PDOS_SEQ_FX_FADE, t0_us);
}

int pdos_birth_in_post(const PdosTl *tl)
{
    return is_birth(tl) && tl->state != PDOS_TL_IDLE && tl->v.birth.post != 0;
}

int pdos_birth_at_setup(const PdosTl *tl)
{
    return is_birth(tl) && tl->state == PDOS_TL_DONE && tl->pc == PDOS_BIRTH_PC_SETUP;
}

/* ---- extension UX5b (begin): pdos_birth.h ---- */
int pdos_birth_pictured(const PdosTl *tl)
{
    return is_birth(tl) && tl->state != PDOS_TL_IDLE && tl->seq == PDOS_SEQ_BIRTH && tl->v.birth.shown != 0;
}
/* ---- extension UX5b (end) ---- */

/* ---- extension BS3 (begin): the accessor of pdos_bsync.h ------------------------------------------------------ */
void pdos_bsync_of(const PdosTl *birth, const PdosTl *post, PdosBsync *out)
{
    memset(out, 0, sizeof *out);
    if (birth == NULL || !is_birth(birth) || birth->state == PDOS_TL_IDLE ||
        birth->seq != PDOS_SEQ_BIRTH) {
        return;                                     /* PDOS_BS_NONE */
    }
    out->frame = birth->frame;
    out->t0_us = birth->grid.t0_us;
    if (birth->state == PDOS_TL_ABANDONED ||
        (post != NULL && is_birth(post) && post->state != PDOS_TL_IDLE)) {
        out->phase = PDOS_BS_ABANDONED;             /* C.8.8: the core's Birth end came first */
        return;
    }
    out->phase = birth->v.birth.bs_phase > PDOS_BS_NONE && birth->v.birth.bs_phase < PDOS_BS_PHASES
                     ? (int)birth->v.birth.bs_phase : PDOS_BS_NONE;
    out->k = (int)birth->v.birth.bs_k;
    out->start = birth->v.birth.bs_start;
    out->len = birth->v.birth.bs_len;
}

int pdos_bsync(PdosBsync *out)
{
    pdos_bsync_of(pdos_seq_birth(), pdos_seq_birth_post(), out);
    return out->phase;
}

const char *pdos_bsync_name(int phase)
{
    static const char *const names[PDOS_BS_PHASES] = {"none", "pre", "fade_out", "fade_in", "pic", "text",
                                                      "clear", "building", "post_fade", "setup", "abandoned"};
    return phase >= 0 && phase < PDOS_BS_PHASES ? names[phase] : "?";
}
/* ---- extension BS3 (end) ---------------------------------------------------------------------------------- */
