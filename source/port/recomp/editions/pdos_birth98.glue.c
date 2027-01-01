/*
 * pdos_birth98.c - the PC-98 edition's Birth program (pdos_birth.h; docs/pc98-graphics-record.md 4.4).
 *
 * What it does, and when, is the program's own code: OVL09's driver 1000:0010 up to the generation, its step function
 * 1834..1D1D with the animation step 1D1E..2365, and the driver's end 056F..05A5, recompiled by editions16.py
 * (pdos_tlrc.h says how a run goes from one wait to the next).  This file holds what stands around it: the program's calls
 * as civ64's primitives on the PC-98 driver's machine (pages of 640 x 400, ports of k 2), the store's files, the schedule
 * of the next call that does anything, the sync marks and the step log.  pdos_birth_bind binds it for that machine; the
 * words the shared accessors read (PdosBirthVars) are v.birth98.b, which is v.birth.
 *
 * The program works in PC-98 pixels.  Its copies and fills take only even ones and are halved here; its text rows are odd
 * and go through pdos_text98_centred, its sprites through pdos_p98_sprite at full resolution.
 *
 * Port choices (the record's 4.4): DOS's English STORY.TXT and BUILDING string; a tick a frame (pdos_set_sound_div(0)) and
 * a fade pass a frame; the generation's calls at every instant with at most one animation step a frame; scene 5's rand from
 * a private generator (MSC's, seeded 1 at each Birth), never the game's stream; the palette at the start from the DAC; the
 * scenes' words from the file's values at each start.  After the end the DAC takes DOS EGA's root colours for DOS's setup.
 *
 * Pure presentation: no emulation, no clock source, no game generator.  Portable C.
 */
#include <stdint.h>
#include <string.h>

#include "pdos_assets.h"
#include "pdos_birth.h"
#include "pdos_bsync.h"
#include "pdos_common.h"
#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_glyph.h"
#include "pdos_p98.h"
#include "pdos_p98st.h"
#include "pdos_tl.h"
#include "../../recomp/editions/pdos_tlrc.h"

#ifdef CIV_NO_EDITION
static const uint8_t g_words[0x98] = {0};
static const uint8_t g_scenes[16] = {0};
static int rc_birth98(DosCpu *c)
{
    return dosc_lost(c);
}
#endif
/*@RECOMP*/

/* the context of a Birth bound without one */
static PdosBirthCtx g_default_ctx;

#define B98_BLINK 0x3C               /* 188A: the frame counter / 60 */
#define B98_REC 40                   /* 1A6B: SPDATA.DAT's record: 20 delays, 20 sprites */
#define B98_DELAYS 20                /* 2356 */
#define B98_ES 0x6Cu                 /* the scenes' words in their segment, behind the schedule */

static PdosBirth98Vars *vars(PdosTl *tl)
{
    return &tl->v.birth98;
}

static PdosBirthCtx *ctx_of(PdosTl *tl)
{
    return tl->ctx != NULL ? (PdosBirthCtx *)tl->ctx : &g_default_ctx;
}

/* extension BS3: the sync mark `phase` with its picture or line k at the current frame, of len frames */
static void bs_mark(PdosTl *tl, int phase, int k, uint32_t len)
{
    PdosBirthVars *v = &vars(tl)->b;
    v->bs_phase = phase;
    v->bs_k = k;
    v->bs_start = tl->frame;
    v->bs_len = len;
}

/* 1884..188F: [1BA8] (a word counted since its clear) / 60, cwd; idiv */
static int16_t blink_q(uint32_t frame, uint32_t fc)
{
    return (int16_t)((int16_t)(uint16_t)((frame - fc) & 0xFFFFu) / B98_BLINK);
}

/* MSC's rand (root 1000:B898) on the private seed: (seed * 343FDh + 269EC3h), bits 16..30 */
static uint16_t rand98(PdosTl *tl)
{
    PdosBirth98Vars *v = vars(tl);
    v->seed = v->seed * 0x343FDu + 0x269EC3u;
    return (uint16_t)((v->seed >> 16) & 0x7FFFu);
}

typedef struct Run {
    TlRc b;                          /* first: a hook's context is either */
    PdosBirth98Vars *v;
    PdosPort a;                      /* the animation's port: the current one on the page of its own word */
    uint32_t seek;                   /* SPDATA.DAT's position */
    uint8_t opened;                  /* the files were opened in this call, the step not logged yet */
    uint8_t stepped;                 /* the animation's delay has passed: this call steps it */
} Run;

/* [bp-20h] fscanf's result; DGROUP */
#define Q_RD ((uint16_t)(TLRC_BP - 0x20u))
#define Q_STATE 0x3BD0u
#define Q_PIC 0x3BD2u
#define Q_ATICK 0x3BB6u
#define Q_AINDEX 0x3BB8u
#define Q_ASUB 0x3BBAu
#define Q_APORT 0x3BCEu
#define Q_WORLD 0x7904u
#define Q_NOW 0x7908u
#define Q_LINES 0x790Au
#define Q_DUE 0x790Eu
#define Q_TABLES 0x74C8u
#define Q_REC 0x8A8Eu
#define Q_TEXT 0xA3EAu
#define Q_PAL 0xBEF6u
#define Q_EARTH 0xBF2Cu
#define Q_BUILDING 0x3B5Cu
#define Q_OVL 0x1E00u
#define Q_SCENES 0x2336u             /* the animation's jump table, in the code */
#define Q_SP (-0x26)
#define Q_SP_DRIVER (-0x1C)
#define PORT_A TLRC_PORT(4)

/* A3EAh: the last STORY.TXT record read, or empty */
static void put_text(Run *r)
{
    uint32_t n = 0u;
    const uint8_t *p = r->v->b.text >= 0 ? pdos_text_line(PDOS_F_STORY_TXT, (uint32_t)r->v->b.text, &n) : NULL;
    n = p == NULL ? 0u : n > 255u ? 255u : n;
    if (n != 0u) {
        tlrc_put(&r->b, Q_TEXT, p, n);
    }
    dosc_w8(&r->b.c, PDOS_RC_TL, (uint16_t)(Q_TEXT + n), 0u);
}

static void pal_of(const Run *r, uint8_t pal[16][3], uint16_t at)
{
    int i;
    for (i = 0; i < 48; i++) {
        pal[i / 3][i % 3] = (uint8_t)dosc_r8(&r->b.c, PDOS_RC_TL, (uint16_t)(at + i));
    }
}

static PdosPort *port_of(Run *r, uint16_t off)
{
    if (off != PORT_A) {
        return tlrc_port(&r->b, off);
    }
    r->a = *r->b.tl->m->cur;
    r->a.s = &r->b.tl->m->page[tlrc_get(&r->b, PORT_A) & 3u];
    return &r->a;
}

/* ---- the fade: a pass a frame (pdos_p98st.h has its arithmetic); 0 when the passes are done --------------------- */
static int fade_step(PdosTl *tl, uint16_t pc)
{
    PdosBirth98Vars *v = vars(tl);
    const char *dos = pc == PDOS_BIRTH98_PC_1ADC ? "OVL09:1AD7" : pc == PDOS_BIRTH98_PC_1BD9 ? "OVL09:1BD4" : "OVL09:0583";
    if (v->pass >= PDOS_P98_FADE_PASSES) {
        return 0;
    }
    pdos_p98_fade_pass(v->cur, v->err, v->pal, v->fade);
    pdos_p98_dac_rgb4(&tl->m->dac, v->cur);
    v->pass++;
    pdos_tl_step(tl, v->fade ? "fade_out" : "fade_in", dos, v->pass);
    tl->pc = pc;
    pdos_tl_wait_frames(tl, 1, dos);
    return 1;
}

/* ---- the program's calls ----------------------------------------------------------------------------------------- */
static void birth_probe(Run *r, DosCpu *c, uint16_t at)
{
    PdosTl *tl = r->b.tl;
    PdosBirth98Vars *v = r->v;
    int32_t i;
    switch (at) {
    case 0x185Cu:
        pdos_tl_step(tl, "state", "OVL09:1858", tlrc_s(&r->b, Q_STATE));
        break;
    case 0x1915u:                                   /* the animation's call: at most one step a frame (port choice) */
        if (r->opened) {
            r->opened = 0u;
            v->b.text = PDOS_BIRTH_TEXT_EMPTY;
            pdos_tl_step(tl, "open", "OVL09:18B6", 0);
        }
        i = tlrc_s(&r->b, Q_AINDEX);
        if (i < 0 || i >= B98_DELAYS) {
            tlrc_set(&r->b, Q_AINDEX, 0);
        }
        if (v->a_frame != PDOS_NONE && v->a_frame == tl->frame) {
            c->ip = 0x1925u;
        }
        break;
    case 0x1D4Cu:
        v->a_frame = tl->frame;
        r->stepped = 1u;
        break;
    case 0x2361u:
        if (r->stepped) {
            r->stepped = 0u;
            pdos_tl_step(tl, "anim", "OVL09:1D1E", tlrc_s(&r->b, Q_PIC) - 1);
        }
        break;
    case 0x1940u:
        pdos_tl_step(tl, "event", "OVL09:1940", tlrc_s(&r->b, Q_LINES));
        break;
    case 0x1A53u:
        pdos_tl_step(tl, "text_line", "OVL09:19EC", tlrc_s(&r->b, Q_LINES));
        break;
    case 0x1ACCu:                                   /* the next picture's number was advanced: this one's */
        v->b.picno = tlrc_s(&r->b, Q_PIC) - 1;
        pdos_tl_step(tl, "picture", "OVL09:1A56", v->b.picno);
        break;
    case 0x1D00u:
        v->b.f_end = tl->frame;
        pdos_tl_step(tl, "story_end", "OVL09:1D00", tlrc_s(&r->b, Q_RD));
        break;
    default:
        break;
    }
}

/* the scene's BIRTHn.PIC into a page, its palette into the program's memory; BIRTHn.SPC */
static void scene_name(char name[16], const char *ext, int32_t n)
{
    memcpy(name, "BIRTH0.", 7);
    memcpy(name + 7, ext, 4);
    name[5] = (char)(n >= 0 && n <= 9 ? '0' + n : '?');
}

static void load_picture(Run *r, int page, const char *name, uint16_t pal)
{
    const PdosP98Pic *q = pdos_p98_pic(name);
    if (q == NULL) {
        pdos_diag_note(PDOS_DIAG_FILE);
        return;
    }
    (void)pdos_load_p98_pic(r->b.tl->m, page, q, 1, 0);
    if (pal != 0u) {
        tlrc_put(&r->b, pal, &q->rgb4[0][0], 48u);
    }
}

static void load_sprites(PdosBirth98Vars *v)
{
    char name[16];
    uint32_t len = 0u;
    const uint8_t *f;
    scene_name(name, "SPC", v->b.picno);
    f = pdos_p98_file(name, &len);
    memset(&v->spc, 0, sizeof v->spc);
    if (f == NULL || pdos_p98_spc_open(f, len, &v->spc) != PDOS_D_OK) {
        memset(&v->spc, 0, sizeof v->spc);
        pdos_diag_note(PDOS_DIAG_FILE);
    }
}

static int birth_hook(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    PdosTl *tl = r->b.tl;
    PdosMach *m = tl->m;
    PdosBirth98Vars *v = r->v;
    uint16_t ret = c->ip;
    tlrc_sync(&r->b);
    if (kind == DOSC_PROBE) {
        birth_probe(r, c, (uint16_t)value);
        return 0;
    }
    if (kind != DOSC_FAR) {
        return 0;
    }
#define A(i) dosc_arg(c, kind, i)
    switch (value) {
    case 0x1AC301A0u:                               /* the stack for a routine's locals */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    case 0x00000470u:
        pdos_tl_tune(tl, (int16_t)A(0), tlrc_here(&r->b, c));
        if (ret == 0x0578u) {
            pdos_tl_step(tl, "post", "OVL09:056F", 0);
        }
        break;
    case 0x00DC000Eu:                               /* the frame counter since its last clear */
        c->ax = (uint16_t)((tl->frame - v->b.fc) & 0xFFFFu);
        break;
    case 0x00DC0012u:
        v->b.fc = tl->frame;
        break;
    case 0x00DC04A8u:
        c->ax = (uint16_t)(pdos_tl_tick(tl) & 0xFFFFu);
        break;
    case 0x00DC043Fu:                               /* kbhit; no key is ever read */
        c->ax = pdos_tl_kbhit(tl) ? 1u : 0u;
        if (ret == 0x184Du && c->ax != 0u && v->b.bs_phase != PDOS_BS_BUILDING) {
            bs_mark(tl, PDOS_BS_BUILDING, 0, 0u);   /* extension BS3 */
        }
        if (ret == 0x197Eu && c->ax != 0u && tlrc_get(&r->b, Q_WORLD) != 0u) {
            pdos_tl_step(tl, "skip", "OVL09:1979", 0);
        }
        break;
    case 0x00DC01ECu:
        pdos_clear_page(m, A(0) < PDOS_PAGES ? A(0) : 0, (uint8_t)A(1));
        break;
    case 0x00DC0255u: {
        PdosPort *to = port_of(r, A(5));
        pdos_copy_rect(tlrc_port(&r->b, A(0)), (int16_t)((int16_t)A(1) / 2), (int16_t)((int16_t)A(2) / 2),
                       (uint16_t)(A(3) / 2u), (uint16_t)(A(4) / 2u), to, (int16_t)((int16_t)A(6) / 2),
                       (int16_t)((int16_t)A(7) / 2));
        if (ret == 0x19B6u) {
            pdos_tl_step(tl, "strip", "OVL09:19B1", 0);
            if (v->b.bs_phase == PDOS_BS_TEXT) {
                bs_mark(tl, PDOS_BS_CLEAR, v->b.bs_k, 0u);  /* extension BS3: text line j cleared */
            }
        }
        break;
    }
    case 0x00DC02A9u:
        pdos_show_page(m, A(0));
        if (ret == 0x1BCAu) {
            v->b.shown = 1;                         /* extension UX5b: a Birth picture shown (the DAC black) */
            pdos_tl_step(tl, "show_picture", "OVL09:1BC5", v->b.picno);
        }
        break;
    case 0x1A1B0392u:                               /* a sprite of the file: its number serves as the handle */
        c->ax = A(0);
        break;
    case 0x00DC02B0u:
        pdos_p98_sprite(&m->page[tlrc_get(&r->b, A(0)) & 3u], &v->spc, (uint32_t)(int32_t)(int16_t)A(3), (int16_t)A(1),
                        (int16_t)A(2));
        break;
    case 0x032101AAu:
        pdos_fill_rect(m->cur, (int16_t)((int16_t)A(0) / 2), (int16_t)((int16_t)A(1) / 2), (int16_t)((int16_t)A(2) / 2),
                       (int16_t)((int16_t)A(3) / 2), A(4));
        pdos_tl_step(tl, "building_clear", "OVL09:1879", 0);
        break;
    case 0x032100E0u:
        if (A(0) == Q_BUILDING) {                   /* DOS's English string (port choice) */
            uint32_t len = 0u;
            const uint8_t *s = pdos_birth_building(&len);
            if (s != NULL) {
                pdos_text98_centred(m->cur, s, (int16_t)A(1), (int16_t)A(2), A(3));
            }
            v->b.bld = 1;
            pdos_tl_step(tl, "building", "OVL09:18AB", A(3));
        } else {
            uint8_t buf[256];
            pdos_text98_centred(m->cur, tlrc_str(&r->b, A(0), buf), (int16_t)A(1), (int16_t)A(2), A(3));
            if (ret == 0x1A21u) {
                bs_mark(tl, PDOS_BS_TEXT, tlrc_s(&r->b, Q_LINES) + 1, 0u);  /* extension BS3: text line j drawn */
            }
        }
        break;
    case 0x1AC302AAu:                               /* fopen: STORY.TXT, then SPDATA.DAT */
        v->b.stream = 0;
        r->opened = 1u;
        c->ax = 1u;
        break;
    case 0x1AC301C4u:
        v->b.stream = -1;
        break;
    case 0x1AC303A4u:                               /* fscanf of one line; the end of the file, or a closed stream: -1 */
        if (v->b.stream >= 0 && (uint32_t)v->b.stream < pdos_text_count(PDOS_F_STORY_TXT)) {
            v->b.text = v->b.stream;
            v->b.stream++;
            put_text(r);
            c->ax = 1u;
            pdos_tl_step(tl, "line", "OVL09:1966", v->b.stream);
        } else {
            c->ax = 0xFFFFu;
            pdos_tl_step(tl, "line", "OVL09:1966", 0);
        }
        break;
    case 0x1AC30A64u:
        r->seek = (uint32_t)A(1) | (uint32_t)A(2) << 16;
        break;
    case 0x1AC302C0u: {                             /* fread of the scene's record */
        static const uint8_t none[B98_REC] = {0};
        uint32_t len = 0u;
        const uint8_t *d = pdos_p98_file("SPDATA.DAT", &len);
        int ok = d != NULL && r->seek <= len && len - r->seek >= B98_REC;
        if (!ok) {
            pdos_diag_note(PDOS_DIAG_FILE);
        }
        tlrc_put(&r->b, A(0), ok ? d + r->seek : none, B98_REC);
        break;
    }
    case 0x1AC30C68u:
        c->ax = rand98(tl);
        break;
    case 0x1DFC0002u: {
        uint8_t buf[256];
        c->ax = (uint16_t)strlen((const char *)tlrc_str(&r->b, A(0), buf));
        break;
    }
    case 0x12FF0088u: {                             /* clamp(v, lo, hi), signed */
        int16_t t = (int16_t)A(0);
        if (t < (int16_t)A(1)) {
            t = (int16_t)A(1);
        }
        if (t > (int16_t)A(2)) {
            t = (int16_t)A(2);
        }
        c->ax = (uint16_t)t;
        pdos_tl_step(tl, "due", "OVL09:1C10", t);
        break;
    }
    case 0x1A1B0322u:                               /* EARTH's map, read there by the generation */
        load_picture(r, (int16_t)A(0), "MAP.PIC", 0u);
        break;
    case 0x1A1B0302u: {
        char name[16];
        scene_name(name, "PIC", v->b.picno);
        load_picture(r, (int16_t)A(0), name, A(2));
        break;
    }
    case 0x1A1B037Cu:
        load_sprites(v);
        break;
    case 0x000006A6u: {                             /* the fade: its first pass now, the others at their frames */
        uint16_t pc = ret == 0x1ADCu   ? (uint16_t)PDOS_BIRTH98_PC_1ADC
                      : ret == 0x1BD9u ? (uint16_t)PDOS_BIRTH98_PC_1BD9 : (uint16_t)PDOS_BIRTH98_PC_0588;
        pal_of(r, v->pal, A(1));
        v->fade = A(0) != 0u;
        v->pass = 0;
        pdos_p98_fade_begin(v->cur, v->err, v->pal, v->fade);
        (void)fade_step(tl, pc);
        if (pc == PDOS_BIRTH98_PC_0588) {           /* extension BS3 */
            bs_mark(tl, PDOS_BS_POST_FADE, 0, PDOS_P98_FADE_PASSES);
        } else if (pc == PDOS_BIRTH98_PC_1BD9) {
            bs_mark(tl, PDOS_BS_FADE_IN, v->b.picno, PDOS_P98_FADE_PASSES);
        } else if (v->b.picno >= 2) {               /* (picture 1's: PRE stays) */
            bs_mark(tl, PDOS_BS_FADE_OUT, v->b.picno, PDOS_P98_FADE_PASSES);
        }
        return 1;
    }
    case 0x00920004u:                               /* wait(n): n - 1 VSYNCs */
        tl->pc = ret == 0x1957u   ? (uint16_t)PDOS_BIRTH98_PC_195A
                 : ret == 0x19C2u ? (uint16_t)PDOS_BIRTH98_PC_19C5 : (uint16_t)PDOS_BIRTH98_PC_1CE8;
        pdos_tl_wait_frames(tl, (int16_t)A(0) - 1, tlrc_here(&r->b, c));
        return 1;
    default:
        break;                                      /* nothing to see */
    }
#undef A
    dosc_ret(c, kind, 0u);
    return 0;
}

/* a run from seg 1E00h:ip on the timeline's words; its DOSC_ result, AX in b.ret when the routine returned */
static int run(PdosTl *tl, uint16_t ip, int sp)
{
    static const uint16_t pages[3] = {0u, 0x1ACCu, 0x1AE0u};
    PdosBirth98Vars *v = vars(tl);
    Run r;
    uint8_t *w;
    int i;
    int k;
    memset(&r, 0, sizeof r);
    r.v = v;
    r.b.unit = "OVL09";
    r.b.seg = Q_OVL;
    tlrc_begin(&r.b, tl, birth_hook, &r, 0x1BE6u, pages, 0u);
    tlrc_set(&r.b, Q_STATE, v->b.state);
    tlrc_set(&r.b, Q_PIC, v->b.pic);
    tlrc_set(&r.b, Q_NOW, v->b.now);
    tlrc_set(&r.b, Q_LINES, v->b.lines);
    tlrc_set(&r.b, Q_DUE, v->b.due);
    tlrc_set(&r.b, Q_RD, v->b.rd);
    tlrc_set(&r.b, Q_WORLD, ctx_of(tl)->world_done);
    tlrc_set(&r.b, Q_EARTH, ctx_of(tl)->earth);
    tlrc_set(&r.b, Q_ATICK, v->a_tick);
    tlrc_set(&r.b, Q_AINDEX, v->a_index);
    tlrc_set(&r.b, Q_ASUB, v->a_sub);
    tlrc_set(&r.b, Q_APORT, PORT_A);
    tlrc_set(&r.b, PORT_A, v->a_page);
    tlrc_put(&r.b, Q_REC, v->rec, B98_REC);
    tlrc_put(&r.b, Q_PAL, &v->pal[0][0], 48u);
    tlrc_set(&r.b, Q_TABLES, (int32_t)PDOS_RC_TLT);
    w = r.b.c.mem + ((size_t)PDOS_RC_TLT << 4);
    memcpy(w, g_words, sizeof g_words);
    memcpy(r.b.c.mem + ((size_t)Q_OVL << 4) + Q_SCENES, g_scenes, sizeof g_scenes);
    for (i = 0; i < PDOS_BIRTH98_ES; i++) {
        dosc_w16(&r.b.c, PDOS_RC_TLT, (uint16_t)(B98_ES + 2 * i), (uint16_t)v->es[i]);
    }
    put_text(&r);
    k = tlrc_run(&r.b, rc_birth98, Q_OVL, ip, sp);
    v->b.state = tlrc_s(&r.b, Q_STATE);
    v->b.pic = tlrc_s(&r.b, Q_PIC);
    v->b.now = tlrc_s(&r.b, Q_NOW);
    v->b.lines = tlrc_s(&r.b, Q_LINES);
    v->b.due = tlrc_s(&r.b, Q_DUE);
    if (ip >= 0x1834u) {                            /* the driver's frame has other words there */
        v->b.rd = tlrc_s(&r.b, Q_RD);
    }
    v->a_tick = tlrc_get(&r.b, Q_ATICK);
    v->a_index = tlrc_s(&r.b, Q_AINDEX);
    v->a_sub = tlrc_s(&r.b, Q_ASUB);
    v->a_page = tlrc_get(&r.b, PORT_A);
    for (i = 0; i < B98_REC; i++) {
        v->rec[i] = (uint8_t)dosc_r8(&r.b.c, PDOS_RC_TL, (uint16_t)(Q_REC + i));
    }
    for (i = 0; i < PDOS_BIRTH98_ES; i++) {
        v->es[i] = (int16_t)(uint16_t)dosc_r16(&r.b.c, PDOS_RC_TLT, (uint16_t)(B98_ES + 2 * i));
    }
    pal_of(&r, v->pal, Q_PAL);
    if (k == DOSC_DONE) {
        v->b.ret = (int16_t)r.b.c.ax;
    }
    return k;
}

/* the next frame at which a call steps the animation (its delay from the current tick, after the last step's
 * frame); PDOS_NONE before the first picture (scene 0 draws nothing) */
static uint32_t anim_next(const PdosTl *tl)
{
    const PdosBirth98Vars *v = &tl->v.birth98;
    uint32_t f0 = v->a_frame != PDOS_NONE && v->a_frame >= tl->frame ? v->a_frame + 1u : tl->frame;
    int32_t i = v->a_index >= 0 && v->a_index < B98_DELAYS ? v->a_index : 0;
    uint16_t delay = (uint16_t)(int16_t)(int8_t)v->rec[i];
    uint32_t t;
    uint16_t d;
    if (v->b.pic - 1 < 1 || v->b.pic - 1 > 8) {
        return PDOS_NONE;
    }
    if (tl->tune_frame == PDOS_NONE) {
        return delay == 0u ? f0 : PDOS_NONE;        /* the counter stays 0 */
    }
    t = f0 >= tl->tune_frame ? pdos_ticks_after(f0 - tl->tune_frame) : 0u;
    d = (uint16_t)((uint16_t)t - (uint16_t)v->a_tick);
    if (d >= delay) {
        return f0;
    }
    return pdos_tick_wait_end(f0, tl->tune_frame, (int32_t)(t + (uint32_t)(delay - d)));
}

/* ---- the step function and its caller --------------------------------------------------------------------------- */
static int post_begin(PdosTl *tl);

/* the hand-over to the setup page */
static int at_setup(PdosTl *tl)
{
    tl->pc = PDOS_BIRTH_PC_SETUP;
    vars(tl)->b.f_setup = tl->frame;
    bs_mark(tl, PDOS_BS_SETUP, 0, 0u);              /* extension BS3 */
    pdos_tl_step(tl, "setup", "R:01A8:087C", 0);
    return 0;
}

/* no edition, or an address the recompiled code does not know: the setup at once */
static int lost(PdosTl *tl)
{
    pdos_diag_note(PDOS_DIAG_SEQ);
    vars(tl)->b.post = 1;
    return at_setup(tl);
}

/* 1834 from its entry or from behind a wait: 1 when it has set a wait, 0 when the call returned (b.ret holds AX), -1 when
 * the program is not there */
static int step(PdosTl *tl, uint16_t ip, int sp)
{
    int k;
    if (sp == TLRC_ENTRY) {
        vars(tl)->b.bld = 0;
    }
    k = run(tl, ip, sp);
    return k == DOSC_WAIT ? 1 : k == DOSC_DONE ? 0 : -1;
}

/* After a return: the generation's loops call again at once (0567..056D once [7904] = 1).  A return of 0 with the
 * world done ends the loop.  A return of 1: the next call that does anything is at the due tick or at the next
 * animation step, or (state 2..5) at a key; a BUILDING call is drawn again at the next quotient change or at the
 * world flag (pdos_tl_wake). */
static int calls(PdosTl *tl)
{
    PdosBirth98Vars *v = vars(tl);
    int n;
    int k;
    for (n = 0; n < 8; n++) {
        if (v->b.ret == 0 && ctx_of(tl)->world_done) {
            pdos_tl_step(tl, "birth_end", "OVL09:056D", v->b.state);
            return post_begin(tl);
        }
        if (v->b.ret != 0) {
            uint32_t f = anim_next(tl);
            uint32_t due = PDOS_NONE;
            if (v->b.lines != 0) {
                due = pdos_tick_wait_end(tl->frame, tl->tune_frame, v->b.due);
            } else if (v->b.now >= v->b.due) {
                due = tl->frame;                    /* "now" stays [7908] before a text line */
            }
            if (due != PDOS_NONE && (f == PDOS_NONE || due < f)) {
                f = due;
            }
            tl->pc = PDOS_BIRTH98_PC_CALL;
            if (v->b.state >= 2 && !pdos_tl_kbhit(tl)) {
                pdos_tl_wait_frame_or_key(tl, f, "OVL09:1934");   /* a key takes BUILDING */
            } else if (f != PDOS_NONE) {
                pdos_tl_wait_until_frame(tl, f, "OVL09:1934");
            } else {
                pdos_tl_hold(tl, "OVL09:1934");     /* never due (not with STORY.TXT) */
            }
            return 1;
        }
        if (v->b.bld && pdos_tl_kbhit(tl)) {
            int16_t q = blink_q(tl->frame, v->b.fc);
            uint32_t f;
            for (f = 1u; f < 2u * B98_BLINK; f++) {
                if (blink_q(tl->frame + f, v->b.fc) != q) {
                    break;
                }
            }
            tl->pc = PDOS_BIRTH98_PC_BUILDING;
            pdos_tl_wait_until_frame(tl, tl->frame + f, "OVL09:1848");
            pdos_tl_wakeable(tl);
            return 1;
        }
        k = step(tl, 0x1834u, TLRC_ENTRY);
        if (k != 0) {
            return k > 0 ? 1 : lost(tl);
        }
    }
    pdos_diag_note(PDOS_DIAG_SEQ);                  /* not reached: a runaway program */
    return 0;
}

/* 056F..0588: the tune off and the fade */
static int post_begin(PdosTl *tl)
{
    vars(tl)->b.post = 1;
    return run(tl, 0x056Fu, Q_SP_DRIVER) == DOSC_WAIT ? 1 : lost(tl);
}

/* 058B..05A5: page 0 cleared, font 1; then what the next overlay does first, and DOS's colours and map slots for DOS's
 * setup page (port choices) */
static int post_end(PdosTl *tl)
{
    PdosMach *m = tl->m;
    uint8_t reg[PDOS_EGA_REGS];
    if (run(tl, 0x058Bu, Q_SP_DRIVER) != DOSC_DONE) {
        return lost(tl);
    }
    m->cur->s = &m->page[0];
    pdos_show_page(m, 0);
    pdos_tl_step(tl, "post_clear", "OVL09:058F", 0);
    if (pdos_ega_regs_root(reg) != 0) {             /* port choice: DOS EGA's colours for DOS's setup */
        pdos_diag_note(PDOS_DIAG_TABLE);
    }
    pdos_ega_dac(&m->dac, reg);
    m->box_texture = 1u;                            /* as DOS's R:01A8:0815 for the setup's boxes */
    (void)pdos_tl_cycle_setup(tl, 1, 0x0F, 0x60, 0x67, "R:1DC4:05ED");   /* DOS's map slots (started only in play) */
    (void)pdos_tl_cycle_setup(tl, 2, 0x0F, 0x68, 0x6F, "R:1DC4:0605");
    (void)pdos_tl_cycle_setup(tl, 3, 0x0F, 0x70, 0x7F, "R:1DC4:061D");
    pdos_tl_step(tl, "pointer", "R:01A8:0875", 0);
    return at_setup(tl);
}

static void clear_vars(PdosTl *tl)
{
    PdosBirth98Vars *v = vars(tl);
    memset(v, 0, sizeof *v);
    v->b.f_end = PDOS_NONE;
    v->b.f_setup = PDOS_NONE;
    v->a_frame = PDOS_NONE;
    pdos_p98_rgb4_of_dac(&tl->m->dac, v->pal);      /* BEF6: the screen's colours (port choice) */
}

/* 0010..0096 at t0 (EARTH's map into page 2 up to the generation's use of it), with the words as the file holds them */
static int prepare(PdosTl *tl)
{
    PdosBirth98Vars *v = vars(tl);
    int i;
    clear_vars(tl);
    v->b.pic = 1;                                   /* [3BD2] (the file's) */
    v->b.stream = -1;
    v->b.text = PDOS_BIRTH_TEXT_EMPTY;
    v->b.fc = tl->frame;
    v->b.ret = 1;
    for (i = 0; i < PDOS_BIRTH98_ES; i++) {
        v->es[i] = (int16_t)(uint16_t)(g_words[B98_ES + 2u * (unsigned)i] | g_words[B98_ES + 2u * (unsigned)i + 1u] << 8);
    }
    v->seed = 1u;                                   /* MSC's srand(1) (port choice: private) */
    bs_mark(tl, PDOS_BS_PRE, 0, 0u);                /* extension BS3 */
    if (run(tl, 0x0010u, TLRC_ENTRY) != DOSC_STOP) {
        return 0;
    }
    pdos_tl_step(tl, "prepare", "OVL09:0010", ctx_of(tl)->earth);
    return 1;
}

int pdos_birth_p98_prog(PdosTl *tl)
{
    uint16_t ip;
    int k;
    switch (tl->pc) {
    case PDOS_BIRTH_PC_START:
        if (tl->seq == PDOS_SEQ_FX_FADE) {          /* C.8.8: the end alone, after an abandoned Birth */
            clear_vars(tl);
            pdos_tl_step(tl, "birth_end", "OVL09:056D", 0);
            return post_begin(tl);
        }
        if (!prepare(tl)) {
            return lost(tl);
        }
        ip = 0x1834u;
        break;
    case PDOS_BIRTH98_PC_CALL:
    case PDOS_BIRTH98_PC_BUILDING: ip = 0x1834u; break;     /* the next call */
    case PDOS_BIRTH98_PC_195A: ip = 0x195Au; break;
    case PDOS_BIRTH98_PC_19C5: ip = 0x19C5u; break;
    case PDOS_BIRTH98_PC_1CE8: ip = 0x1CE8u; break;
    case PDOS_BIRTH98_PC_1ADC:
    case PDOS_BIRTH98_PC_1BD9:
    case PDOS_BIRTH98_PC_0588:
        if (fade_step(tl, tl->pc)) {
            return 1;
        }
        if (tl->pc == PDOS_BIRTH98_PC_0588) {
            return post_end(tl);
        }
        ip = 0x1ADFu;
        if (tl->pc == PDOS_BIRTH98_PC_1BD9) {
            bs_mark(tl, PDOS_BS_PIC, vars(tl)->b.picno, 0u);        /* extension BS3: the fade in's end */
            ip = 0x1BDCu;
        }
        break;
    default:
        pdos_diag_note(PDOS_DIAG_SEQ);              /* PDOS_BIRTH_PC_SETUP or a bad label: nothing to run */
        return 0;
    }
    k = step(tl, ip, ip == 0x1834u ? TLRC_ENTRY : Q_SP);
    return k > 0 ? 1 : k == 0 ? calls(tl) : lost(tl);
}
