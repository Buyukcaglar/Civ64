/*
 * pdos_intro.c - the intro, credits and logo of the DOS program and of the PC-98 edition (pdos_intro.h), run by the
 * timeline engine (pdos_tl.h).
 *
 * What the intro does, and when, is the programs' own code: O2:01CD..0BD6 of the DOS CIV.EXE and OVL04 1000:02B4..08D0 of
 * the PC-98 one, recompiled by editions16.py (pdos_tlrc.h says how a run goes from one wait to the next).  This file holds
 * what stands around it: the program's calls as civ64's primitives, the store's pictures and CREDITS.TXT, the waits of the
 * engine in the place of the program's loops, the step log, and the functions of pdos_intro.h.
 *
 * Pure presentation: no emulation, no clock source, no generator.  Portable C.
 */
#include <stdint.h>
#include <string.h>

#include "pdos_assets.h"
#include "pdos_common.h"
#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_glyph.h"
#include "pdos_intro.h"
#include "pdos_p98st.h"
#include "pdos_pal.h"
#include "pdos_tl.h"
#include "../../recomp/editions/pdos_tlrc.h"

#if defined(CIV_NO_EDITION) || defined(CIV_NO_DOS)
static int rc_intro(DosCpu *c)
{
    return dosc_lost(c);
}
#endif
#if defined(CIV_NO_EDITION) || defined(CIV_NO_PC98)
static int rc_intro98(DosCpu *c)
{
    return dosc_lost(c);
}
#endif
/*@RECOMP*/

/* the context of an intro bound without one */
static PdosIntroCtx g_default_ctx;

static PdosIntroCtx *ctx_of(PdosTl *tl)
{
    return tl->ctx != NULL ? (PdosIntroCtx *)tl->ctx : &g_default_ctx;
}

typedef struct Run {
    TlRc b;                          /* first: a hook's context is either */
    PdosIntroVars *v;
    PdosIntroCtx *ctx;
    uint16_t cue;                    /* the last comparison of the column passed */
    uint8_t caught;                  /* the column was advanced to catch up, the step not logged yet */
    uint8_t flushed;                 /* the input was flushed after the hold */
    uint8_t xheld;                   /* v->x is final: [bp-48h] serves another loop now */
    int32_t skip;                    /* PC-98: the gleam's steps already shown */
} Run;

/* words of a frame */
#define BP(d) ((uint16_t)(TLRC_BP - (d)))
/* DOS: [bp-48h] the column, [bp-4Eh] the logo's handle; DGROUP */
#define D_X BP(0x48u)
#define D_LOGO BP(0x4Eu)
#define D_VGA 0xD762u
#define D_TEXT 0xBA06u
#define D_PRE 0x6B32u
#define D_OVL 0x2374u
#define D_SP (-0x50)
/* PC-98 */
#define Q_X BP(8u)
#define Q_TEXT 0xA3EAu
#define Q_PAL 0xBEF6u
#define Q_OVL 0x1E00u
#define Q_SP (-0x16)

static void start_vars(PdosIntroVars *v)
{
    v->line = 0;
    v->text = -1;
    v->pre = PDOS_INTRO_PRE_NONE;
    v->f_logo = PDOS_NONE;
    v->f_off = PDOS_NONE;
    v->f_title = PDOS_NONE;
    v->at_title = 0;
    v->x = 0;
    v->step = 0;
}

/* the program has returned: the title menu is next */
static int at_title(PdosTl *tl, const char *dos)
{
    PdosIntroVars *v = &tl->v.intro;
    tl->pc = PDOS_INTRO_PC_TITLE;
    v->at_title = 1;
    v->f_title = tl->frame;
    pdos_tl_step(tl, "title", dos, v->pre);
    return 0;
}

/* no edition, or an address the recompiled code does not know: the title at once */
static int lost(PdosTl *tl, const char *dos)
{
    pdos_diag_note(PDOS_DIAG_SEQ);
    tl->v.intro.pre = PDOS_INTRO_PRE_KEY;
    return at_title(tl, dos);
}

/* ==== the DOS program ================================================================================================ */
/* record i of CREDITS.TXT at BA06h; -1: the empty string */
static void dos_text(Run *r, int32_t i)
{
    uint32_t len = 0u;
    const uint8_t *t = i >= 0 ? pdos_text_line(PDOS_F_CREDITS_TXT, (uint32_t)i, &len) : NULL;
    if (t == NULL) {
        len = 0u;
    } else {
        if (len > PDOS_TEXT_RECORD_MAX) {
            len = PDOS_TEXT_RECORD_MAX;
        }
        tlrc_put(&r->b, D_TEXT, t, len);
    }
    dosc_w8(&r->b.c, PDOS_RC_TL, (uint16_t)(D_TEXT + len), 0u);
}

/* R:1FA1:0220 / 026C: a picture with its palette, or the palette only.  A picture the store does not give leaves the page
 * as it is (pdos_pic counts it). */
static void dos_load(PdosTl *tl, int page, int file_id, int pixels)
{
    const PdosPic *pic = pdos_pic(file_id);
    if (pic != NULL) {
        (void)pdos_load_pic(tl->m, page, pic, pixels, 1);
    }
}

/* the logo cut out of its page, kept in the context until the program frees it */
static void grab_logo(PdosTl *tl, PdosIntroCtx *c, int page, int16_t x, int16_t y, int16_t w, int16_t h)
{
    PdosShapeBuf grab;
    pdos_grab(&tl->m->page[page], x, y, w, h, &grab);
    memset(&c->logo, 0, sizeof c->logo);
    if (grab.own != NULL && grab.sh.w == PDOS_INTRO_LOGO_W && grab.sh.h == PDOS_INTRO_LOGO_H) {
        memcpy(c->logo_px, grab.own, sizeof c->logo_px);
        c->logo.w = PDOS_INTRO_LOGO_W;
        c->logo.h = PDOS_INTRO_LOGO_H;
        c->logo.px = c->logo_px;
    }
    pdos_shapebuf_free(&grab);
}

static int dos_wait(PdosTl *tl, uint16_t pc)
{
    tl->pc = pc;
    return 1;
}

/* the probes: what the step log says, and the two polls of the sound driver's tick whose target is then in ax */
static int dos_probe(Run *r, DosCpu *c, uint16_t at)
{
    PdosTl *tl = r->b.tl;
    PdosIntroVars *v = r->v;
    switch (at) {
    case 0x03D2u:                                   /* EGA: the page composed next, stored by this instruction */
        pdos_tl_step(tl, "ega_page", "O2:03C2", (int16_t)c->ax);
        return 0;
    case 0x06BDu:
        pdos_tl_step(tl, "ega_page", "O2:06AD", (int16_t)c->ax);
        return 0;
    case 0x0442u:
        pdos_tl_step(tl, "column_a", "O2:03D4", tlrc_s(&r->b, D_X));
        return 0;
    case 0x079Cu:
        pdos_tl_step(tl, "column_b", "O2:06BF", tlrc_s(&r->b, D_X));
        return 0;
    case 0x049Du:
    case 0x07FAu:
        r->caught = 1u;
        return 0;
    case 0x04BDu:
        pdos_tl_wait_tick(tl, (int16_t)c->ax, "O2:04A0");
        return dos_wait(tl, PDOS_INTRO_PC_O2_04C1);
    case 0x0826u:
        pdos_tl_wait_tick_or_key(tl, (int16_t)c->ax, "O2:07FD");
        return dos_wait(tl, PDOS_INTRO_PC_O2_082A);
    case 0x04D9u:
        pdos_tl_step(tl, "loop_a_end", "O2:04D9", tlrc_s(&r->b, D_X));
        return 0;
    case 0x0842u:
        pdos_tl_step(tl, "loop_b_end", "O2:0842", tlrc_s(&r->b, D_X));
        return 0;
    case 0x0A0Fu:
        pdos_tl_step(tl, "preselect", "O2:09D7", tlrc_s(&r->b, D_PRE));
        return 0;
    case 0x0AB4u:
        v->f_logo = tl->frame;
        return 0;
    case 0x0B26u:
        if (r->flushed) {
            pdos_tl_step(tl, "preselect", "O2:0B20", tlrc_s(&r->b, D_PRE));
        }
        v->x = tlrc_s(&r->b, D_X);
        r->xheld = 1u;
        return 0;
    case 0x0B52u:
        if (tl->m->vga == 0u) {
            pdos_tl_step(tl, "ega_page", "O2:0B4E", r->b.page);
        }
        v->f_off = tl->frame;
        return 0;
    case 0x0542u:
    case 0x0570u:
    case 0x08C7u:
    case 0x08F4u:
    case 0x09A2u:                                   /* the line emptied */
        v->text = -1;
        pdos_tl_step(tl, "clear", tlrc_name("O2", r->cue), tlrc_s(&r->b, D_X));
        return 0;
    default:
        r->cue = at;
        return 0;
    }
}

/* O2:19A3, fscanf of one line: at the end of the file the buffer keeps what it holds */
static void dos_line(Run *r)
{
    PdosTl *tl = r->b.tl;
    PdosIntroVars *v = r->v;
    int32_t n = 0;
    if (v->line >= 0 && (uint32_t)v->line < pdos_text_count(PDOS_F_CREDITS_TXT)) {
        v->text = v->line;
        n = ++v->line;
        dos_text(r, v->text);
    }
    pdos_tl_step(tl, "line", tlrc_name("O2", r->cue), n);
}

static int dos_hook(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    PdosTl *tl = r->b.tl;
    PdosIntroVars *v = r->v;
    uint16_t font = r->b.font;
    uint16_t ret = c->ip;
    uint8_t buf[256];
    tlrc_sync(&r->b);
    if (r->b.font != font && ret < 0x0B00u) {       /* the credits' font */
        pdos_tl_step(tl, "font", "O2:052C", r->b.font);
    }
    if (kind == DOSC_PROBE) {
        return dos_probe(r, c, (uint16_t)value);
    }
    if (value == 0x01A8046Cu) {                     /* named after its argument's address in the step log */
        pdos_tl_tune(tl, (int16_t)dosc_arg(c, kind, 0), "O2:0339");
        dosc_ret(c, kind, 0u);
        return 0;
    }
    if (tlrc_dos(&r->b, c, kind, value)) {
        switch (ret) {
        case 0x02E1u: pdos_tl_step(tl, "prepare", "O2:01CD", 0); break;
        case 0x0473u: pdos_tl_step(tl, "ega_show", "O2:046E", r->b.page); break;
        case 0x07CDu: pdos_tl_step(tl, "ega_show", "O2:07C8", r->b.page); break;
        case 0x0ADCu: pdos_tl_step(tl, "strip", "O2:0AD7", tlrc_s(&r->b, D_X) / PDOS_INTRO_STRIP_W); break;
        default: break;
        }
        return 0;
    }
#define A(i) dosc_arg(c, kind, i)
    switch (value) {
    case 0x0000082Cu:
        pdos_ega_root_map(tl->m);
        break;
    case 0x1FA10220u:
        dos_load(tl, (int16_t)A(0), ret == 0x0228u ? PDOS_F_LOGO_PIC : ret == 0x025Bu ? PDOS_F_BIRTH0_PIC : PDOS_F_BIRTH1_PIC, 1);
        break;
    case 0x1FA1026Cu:
        dos_load(tl, 0, PDOS_F_LOGO_PIC, 0);
        break;
    case 0x0000077Du:
        grab_logo(tl, r->ctx, A(0) < PDOS_PAGES ? A(0) : 1, (int16_t)A(1), (int16_t)A(2), (int16_t)A(3), (int16_t)A(4));
        c->ax = 1u;
        break;
    case 0x0000084Du:
        pdos_sprite(tlrc_port(&r->b, A(0)), (int16_t)A(1), (int16_t)A(2), &r->ctx->logo);
        if (ret == 0x0A86u) {
            pdos_tl_step(tl, "logo", "O2:0A53", 0);
        } else {
            pdos_tl_step(tl, "logo_page", "O2:0B52", 0);
        }
        break;
    case 0x1DC40523u:
        memset(&r->ctx->logo, 0, sizeof r->ctx->logo);
        pdos_tl_step(tl, "show", "O2:0B93", 0);
        break;
    case 0x20450698u:                               /* fopen: CREDITS.TXT from its start */
        v->line = 0;
        c->ax = 1u;
        break;
    case 0x018200B3u:
        pdos_text_centred(tl->m->cur, tlrc_str(&r->b, A(0), buf), (int16_t)A(1), (int16_t)A(2), A(3));
        break;
    case 0x00000A4Eu:                               /* the tick: the two polls wait at their probes, the logo's here */
        if (r->caught) {
            r->caught = 0u;
            pdos_tl_step(tl, "catch_up", "O2:049D", tlrc_s(&r->b, D_X));
        }
        if (ret == 0x0A1Eu) {
            pdos_tl_wait_tick(tl, PDOS_INTRO_LOGO_TICK, "O2:0A19");
            return dos_wait(tl, PDOS_INTRO_PC_O2_0A53);
        }
        c->ax = ret == 0x04A5u || ret == 0x080Bu ? 0u : (uint16_t)(pdos_tl_tick(tl) & 0xFFFFu);
        break;
    case 0x20452098u:                               /* kbhit: in a loop with a wait, the engine's test */
        if (ret == 0x0802u) {
            if (r->caught) {
                r->caught = 0u;
                pdos_tl_step(tl, "catch_up", "O2:07FA", tlrc_s(&r->b, D_X));
            }
            c->ax = 0u;
        } else if (ret == 0x0B17u) {
            pdos_tl_wait_key_step(tl, PDOS_INTRO_HOLD_PERIOD, PDOS_INTRO_HOLD_COUNT, "O2:0AF6");
            return dos_wait(tl, PDOS_INTRO_PC_O2_0B1B);
        } else {
            c->ax = pdos_tl_kbhit(tl) ? 1u : 0u;
        }
        break;
    case 0x1D050AC9u:
        c->ax = (uint16_t)pdos_tl_getkey(tl, "O2:09EC");
        break;
    case 0x04034545u:
        pdos_tl_flush(tl, "O2:0B1B");
        r->flushed = 1u;
        break;
    case 0x01820134u:
        pdos_tl_wait_frames(tl, (int16_t)A(0), "O2:0AE3");
        return dos_wait(tl, PDOS_INTRO_PC_O2_0AE8);
    case 0x000007B5u:                               /* the dissolve is the intro's tail */
        pdos_tl_dissolve(tl, (int16_t)A(0), A(1), "O2:0B8B");
        pdos_tl_tail(tl);
        return dos_wait(tl, PDOS_INTRO_PC_O2_0B90);
    default:
        if (value == ((uint32_t)D_OVL << 16 | 0x19A3u)) {
            dos_line(r);
            dosc_ret(c, DOSC_FAR, 0u);              /* push cs, call near: a far routine */
            return 0;
        }
        break;                                      /* the sprite arena, the frame counter's clear: nothing to do */
    }
#undef A
    dosc_ret(c, kind, 0u);
    return 0;
}

int pdos_intro_prog(PdosTl *tl)
{
    static const uint16_t pages[3] = {0x19D4u, 0x19E8u, 0x19FCu};
    static const struct {
        uint16_t pc, ip;
    } at[] = {
        {PDOS_INTRO_PC_START, 0x01CDu},     {PDOS_INTRO_PC_O2_04C1, 0x04C1u}, {PDOS_INTRO_PC_O2_082A, 0x082Au},
        {PDOS_INTRO_PC_O2_0A53, 0x0A53u},   {PDOS_INTRO_PC_O2_0AE8, 0x0AEBu}, {PDOS_INTRO_PC_O2_0B1B, 0x0B1Bu},
        {PDOS_INTRO_PC_O2_0B90, 0x0B93u},
    };
    PdosIntroVars *v = &tl->v.intro;
    Run r;
    size_t i;
    int k;
    for (i = 0; i < sizeof at / sizeof at[0] && at[i].pc != tl->pc; i++) {
    }
    if (i == sizeof at / sizeof at[0]) {
        pdos_diag_note(PDOS_DIAG_SEQ);              /* the title or a bad label: nothing to run */
        return 0;
    }
    memset(&r, 0, sizeof r);
    r.v = v;
    r.ctx = ctx_of(tl);
    r.b.unit = "O2";
    r.b.seg = D_OVL;
    if (tl->pc == PDOS_INTRO_PC_START) {
        start_vars(v);
    }
    tlrc_begin(&r.b, tl, dos_hook, &r, 0x00AAu, pages, 0xFFFFu);
    tlrc_set(&r.b, D_VGA, tl->m->vga);
    tlrc_set(&r.b, D_PRE, v->pre);
    tlrc_set(&r.b, D_X, v->x);
    tlrc_set(&r.b, D_LOGO, 1);
    dos_text(&r, v->text);
    k = tlrc_run(&r.b, rc_intro, D_OVL, at[i].ip, D_SP);
    v->pre = tlrc_s(&r.b, D_PRE);
    if (!r.xheld && tl->pc != PDOS_INTRO_PC_O2_0B90) {
        v->x = tlrc_s(&r.b, D_X);
    }
    if (k == DOSC_WAIT) {
        return 1;
    }
    return k == DOSC_DONE ? at_title(tl, "R:01A8:0486") : lost(tl, "R:01A8:0486");
}

/* ==== the PC-98 program ============================================================================================= *
 * It works in PC-98 pixels; every coordinate it passes to a copy is even, and here is halved: the ports of the PC-98
 * driver's pages have k = 2.  Its wait(n) returns after n - 1 VSYNCs, and the pan's pace is the CPU's (the record's 4.2,
 * 9), so these are the port's choices: one fade pass and one gleam step a frame, one pan column every P98_STEP_FRAMES
 * frames of 56.42 Hz, whose 320 columns then take about the time of DOS's pan. */
#define P98_STEP_FRAMES 10

/* CREDITS.TXT as the program's fscanf reads it in text mode: lines ended by CR LF or LF, Ctrl-Z the end */
static void p98_lines(PdosIntroCtx *c)
{
    uint32_t n = 0u;
    uint32_t i = 0u;
    const uint8_t *p = pdos_p98_file("CREDITS.TXT", &n);
    c->p98_lines = 0;
    while (p != NULL && i < n && p[i] != 0x1Au && c->p98_lines < PDOS_INTRO_P98_LINES) {
        uint32_t a = i;
        while (i < n && p[i] != 0x0Au && p[i] != 0x1Au) {
            i++;
        }
        c->p98_off[c->p98_lines] = (uint16_t)a;
        c->p98_len[c->p98_lines] = (uint8_t)(i - a > 255u ? 255u : i - a);
        if (c->p98_len[c->p98_lines] > 0u && p[a + c->p98_len[c->p98_lines] - 1u] == 0x0Du) {
            c->p98_len[c->p98_lines]--;
        }
        c->p98_lines++;
        if (i < n && p[i] == 0x0Au) {
            i++;
        }
    }
}

static void p98_text(Run *r, int32_t i)
{
    uint32_t n = 0u;
    uint32_t len = 0u;
    const uint8_t *p = pdos_p98_file("CREDITS.TXT", &n);
    if (i >= 0 && i < r->ctx->p98_lines && p != NULL) {
        len = r->ctx->p98_len[i];
        tlrc_put(&r->b, Q_TEXT, p + r->ctx->p98_off[i], len);
    }
    dosc_w8(&r->b.c, PDOS_RC_TL, (uint16_t)(Q_TEXT + len), 0u);
}

/* the program's palette (16 x 3 bytes at BEF6h) and the context's */
static void p98_pal_out(Run *r, uint8_t pal[16][3], uint16_t at)
{
    int i;
    for (i = 0; i < 48; i++) {
        pal[i / 3][i % 3] = (uint8_t)dosc_r8(&r->b.c, PDOS_RC_TL, (uint16_t)(at + i));
    }
}

/* a picture into a page; `pal`: its palette into the program's memory (not the DAC), 0 none */
static void p98_load(Run *r, int page, const char *name, uint16_t pal)
{
    const PdosP98Pic *q = pdos_p98_pic(name);
    if (q != NULL) {
        (void)pdos_load_p98_pic(r->b.tl->m, page, q, 1, 0);
        if (pal != 0u) {
            tlrc_put(&r->b, pal, &q->rgb4[0][0], 48u);
        }
    }
}

/* after the pan a wait belongs to the intro's tail */
static int p98_wait(PdosTl *tl, uint16_t pc)
{
    tl->pc = pc;
    if (pc >= PDOS_INTRO_P98_FADE_OUT2) {
        pdos_tl_tail(tl);
    }
    return 1;
}

/* one pass of the root's fade (pdos_p98st.h has its arithmetic), then a frame; 0 when the passes are done */
static int p98_fade_step(PdosTl *tl, uint16_t pc)
{
    PdosIntroCtx *c = ctx_of(tl);
    PdosIntroVars *v = &tl->v.intro;
    int out = pc == PDOS_INTRO_P98_FADE_OUT1 || pc == PDOS_INTRO_P98_FADE_OUT2;
    const char *dos = pc == PDOS_INTRO_P98_FADE_OUT1 ? "OVL04:0440"
                      : pc == PDOS_INTRO_P98_FADE_IN1 ? "OVL04:04A3"
                      : pc == PDOS_INTRO_P98_FADE_OUT2 ? "OVL04:0840" : "OVL04:0880";
    if (v->step >= PDOS_P98_FADE_PASSES) {
        return 0;
    }
    pdos_p98_fade_pass(c->p98_cur, c->p98_err, c->p98_pal, out);
    pdos_p98_dac_rgb4(&tl->m->dac, c->p98_cur);
    v->step++;
    pdos_tl_step(tl, out ? "fade_out" : "fade_in", dos, v->step);
    pdos_tl_wait_frames(tl, 1, dos);
    return p98_wait(tl, pc);
}

static int p98_hook(DosCpu *c, int kind, uint32_t value)
{
    Run *r = (Run *)c->ctx;
    PdosTl *tl = r->b.tl;
    PdosMach *m = tl->m;
    PdosIntroVars *v = r->v;
    uint16_t font = r->b.font;
    uint16_t ret = c->ip;
    uint8_t buf[256];
    tlrc_sync(&r->b);
    if (r->b.font != font && ret > 0x04B0u && ret < 0x0800u) {
        pdos_tl_step(tl, "font", "OVL04:04BA", r->b.font);
    }
    if (kind == DOSC_PROBE) {
        uint16_t at = (uint16_t)value;
        if (at == 0x04D0u || at == 0x04FDu || at == 0x064Cu || at == 0x0730u) {
            v->text = -1;
            pdos_tl_step(tl, "clear", tlrc_name("OVL04", r->cue), tlrc_s(&r->b, Q_X));
        } else {
            r->cue = at;
        }
        return 0;
    }
#define A(i) dosc_arg(c, kind, i)
    if (kind == DOSC_NEAR) {                        /* 0EE4, fscanf of one line */
        int32_t n = 0;
        if (v->line >= 0 && v->line < r->ctx->p98_lines) {
            v->text = v->line;
            n = ++v->line;
            p98_text(r, v->text);
        }
        pdos_tl_step(tl, "line", tlrc_name("OVL04", r->cue), n);
        dosc_ret(c, DOSC_FAR, 0u);                  /* push cs, call near: a far routine */
        return 0;
    }
    switch (value) {
    case 0x1AC301A0u:                               /* the stack for a routine's locals */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    case 0x00DC01C9u:                               /* memory: any segment but 0 */
    case 0x00920045u:
        c->ax = 1u;
        break;
    case 0x1AC302AAu:                               /* fopen */
        v->line = 0;
        c->ax = 1u;
        break;
    case 0x00DC01ECu:
        pdos_clear_page(m, A(0) < PDOS_PAGES ? A(0) : 0, (uint8_t)A(1));
        if (ret == 0x0435u) {
            pdos_tl_step(tl, "prepare", "OVL04:02B4", 0);
        }
        break;
    case 0x00DC0255u:
        pdos_copy_rect(tlrc_port(&r->b, A(0)), (int16_t)((int16_t)A(1) / 2), (int16_t)((int16_t)A(2) / 2),
                       (uint16_t)(A(3) / 2u), (uint16_t)(A(4) / 2u), tlrc_port(&r->b, A(5)), (int16_t)((int16_t)A(6) / 2),
                       (int16_t)((int16_t)A(7) / 2));
        break;
    case 0x00DC02A9u:
        pdos_show_page(m, A(0));
        if (ret == 0x0876u) {
            pdos_tl_step(tl, "logo", "OVL04:0850", 0);
            v->f_logo = tl->frame;
        }
        break;
    case 0x00DC043Fu:
        c->ax = pdos_tl_kbhit(tl) ? 1u : 0u;
        break;
    case 0x1A1B02E2u:
        p98_load(r, (int16_t)A(0), "BIRTH0.PIC", 0u);
        break;
    case 0x1A1B0302u:
        p98_load(r, (int16_t)A(0), ret == 0x0424u ? "BIRTH1.PIC" : "LOGO.PIC", A(2));
        break;
    case 0x032100E0u:
        pdos_text98_centred(m->cur, tlrc_str(&r->b, A(0), buf), (int16_t)A(1), (int16_t)A(2), A(3));
        break;
    case 0x00000470u:
        pdos_tl_tune(tl, (int16_t)A(0), "OVL04:0469");
        break;
    case 0x0000067Cu:
        pdos_tl_flush(tl, "OVL04:0833");
        break;
    case 0x000006A6u: {                             /* the fade: its first pass now, the others at their frames */
        uint16_t pc = ret == 0x0445u ? (uint16_t)PDOS_INTRO_P98_FADE_OUT1
                      : ret == 0x04A8u ? (uint16_t)PDOS_INTRO_P98_FADE_IN1
                      : ret == 0x0845u ? (uint16_t)PDOS_INTRO_P98_FADE_OUT2 : (uint16_t)PDOS_INTRO_P98_FADE_IN2;
        p98_pal_out(r, r->ctx->p98_pal, A(1));
        pdos_p98_fade_begin(r->ctx->p98_cur, r->ctx->p98_err, r->ctx->p98_pal, A(0) != 0u);
        v->step = 0;
        return p98_fade_step(tl, pc);
    }
    case 0x00DC0286u:                               /* SetPalette: the gleam's copy, unless this step was shown before */
        if (r->skip == 0) {
            p98_pal_out(r, r->ctx->p98_cur, A(0));
            pdos_p98_dac_rgb4(&m->dac, r->ctx->p98_cur);
        }
        break;
    case 0x00920004u:
        if (ret < 0x02B4u) {                        /* in the gleam */
            if (r->skip > 0) {
                r->skip--;
                break;
            }
            pdos_tl_step(tl, "gleam", "OVL04:08A1", v->step);
            pdos_tl_wait_frames(tl, 1, "OVL04:1000:0000");
            return p98_wait(tl, PDOS_INTRO_P98_GLEAM);
        }
        if (ret == 0x0815u) {                       /* the pan's column */
            pdos_tl_step(tl, "column", "OVL04:04B0", tlrc_s(&r->b, Q_X) - 1);
            pdos_tl_wait_frame_or_key(tl, tl->frame + P98_STEP_FRAMES, "OVL04:0810");
            return p98_wait(tl, PDOS_INTRO_P98_PAN);
        }
        pdos_tl_wait_frames(tl, (int16_t)A(0) - 1, ret == 0x0891u ? "OVL04:088C" : "OVL04:08AB");
        return p98_wait(tl, ret == 0x0891u ? PDOS_INTRO_P98_HOLD1 : PDOS_INTRO_P98_HOLD2);
    default:
        break;                                      /* set-up of the machine without a visible effect */
    }
#undef A
    dosc_ret(c, kind, 0u);
    return 0;
}

#define P98_GLEAM_FIRST 4            /* 0898: the gleam's first entry, the step it starts with */

int pdos_intro_p98_prog(PdosTl *tl)
{
    static const uint16_t pages[3] = {0u, 0x1ACCu, 0x1AE0u};
    PdosIntroVars *v = &tl->v.intro;
    PdosIntroCtx *ctx = ctx_of(tl);
    Run r;
    uint16_t ip;
    int k;
    memset(&r, 0, sizeof r);
    switch (tl->pc) {
    case PDOS_INTRO_PC_START:
        start_vars(v);
        p98_lines(ctx);
        ip = 0x02B4u;
        break;
    case PDOS_INTRO_P98_FADE_OUT1:
    case PDOS_INTRO_P98_FADE_IN1:
    case PDOS_INTRO_P98_FADE_OUT2:
    case PDOS_INTRO_P98_FADE_IN2:
        if (p98_fade_step(tl, tl->pc)) {
            return 1;
        }
        ip = tl->pc == PDOS_INTRO_P98_FADE_OUT1 ? 0x0448u : tl->pc == PDOS_INTRO_P98_FADE_IN1 ? 0x04ABu
             : tl->pc == PDOS_INTRO_P98_FADE_OUT2 ? 0x0848u : 0x0888u;
        break;
    case PDOS_INTRO_P98_PAN:
        ip = 0x0818u;
        break;
    case PDOS_INTRO_P98_HOLD1:
        v->step = P98_GLEAM_FIRST;
        v->f_off = tl->frame;
        ip = 0x0894u;
        break;
    case PDOS_INTRO_P98_GLEAM:                      /* the routine again, past the steps already shown */
        v->step++;
        r.skip = v->step - P98_GLEAM_FIRST;
        ip = 0x0894u;
        break;
    case PDOS_INTRO_P98_HOLD2:
        ip = 0x08B3u;
        break;
    default:
        pdos_diag_note(PDOS_DIAG_SEQ);
        return 0;
    }
    r.v = v;
    r.ctx = ctx;
    r.b.unit = "OVL04";
    r.b.seg = Q_OVL;
    tlrc_begin(&r.b, tl, p98_hook, &r, 0x1BE6u, pages, 0u);
    tlrc_set(&r.b, Q_X, v->x);
    tlrc_put(&r.b, Q_PAL, &ctx->p98_pal[0][0], 48u);
    p98_text(&r, v->text);
    k = tlrc_run(&r.b, rc_intro98, Q_OVL, ip, ip == 0x02B4u ? TLRC_ENTRY : Q_SP);
    p98_pal_out(&r, ctx->p98_pal, Q_PAL);
    if (tl->pc != PDOS_INTRO_P98_FADE_OUT1 && tl->pc != PDOS_INTRO_P98_FADE_IN1) {
        v->x = tlrc_s(&r.b, Q_X);                   /* before the pan the word holds something else */
    }
    if (k == DOSC_WAIT) {
        return 1;
    }
    v->pre = PDOS_INTRO_PRE_KEY;                    /* no shortcut: the title menu as after DOS's logo */
    return k == DOSC_DONE ? at_title(tl, "OVL04:08D0") : lost(tl, "OVL04:08D0");
}

/* ---- set-up ----------------------------------------------------------------------------------------------- */
void pdos_intro_bind(PdosTl *tl, PdosMach *m, PdosTlSession *ses, PdosIntroCtx *ctx)
{
    pdos_tl_bind(tl, m != NULL && m->p98 != 0u ? pdos_intro_p98_prog : pdos_intro_prog, m, ses,
                 ctx != NULL ? ctx : &g_default_ctx);
}

static int is_intro(const PdosTl *tl)
{
    return tl->prog == pdos_intro_prog || tl->prog == pdos_intro_p98_prog;
}

int pdos_intro_phase(const PdosTl *tl)
{
    if (tl->prog == pdos_intro_p98_prog) {
        return tl->pc == PDOS_INTRO_PC_START || tl->pc == PDOS_INTRO_P98_FADE_OUT1 || tl->pc == PDOS_INTRO_P98_FADE_IN1 ||
                       (tl->pc == PDOS_INTRO_P98_PAN && tl->nkeys == 0u)
                   ? PDOS_INTRO_PH_PAN
                   : PDOS_INTRO_PH_LATE;
    }
    if (tl->pc == PDOS_INTRO_PC_O2_0B90) {
        return PDOS_INTRO_PH_DISSOLVE;
    }
    return (tl->pc == PDOS_INTRO_PC_START || tl->pc == PDOS_INTRO_PC_O2_04C1 || tl->pc == PDOS_INTRO_PC_O2_082A) &&
                   tl->nkeys == 0u
               ? PDOS_INTRO_PH_PAN
               : PDOS_INTRO_PH_LATE;
}

void pdos_intro_start(PdosTl *tl, uint64_t t0_us)
{
    pdos_tl_start(tl, PDOS_SEQ_INTRO, t0_us);
}

void pdos_intro_settle(PdosTl *tl)
{
    PdosMach *m = tl->m;
    if (!is_intro(tl) || m == NULL || m->vga != 0u) {
        return;
    }
    if (m->shown != 0u && m->shown < PDOS_PAGES) {
        memcpy(m->page[0].px, m->page[m->shown].px, (size_t)m->page[0].stride * (size_t)m->page[0].h);
        pdos_show_page(m, 0);
    }
    m->cur->s = &m->page[0];
}

int pdos_intro_at_title(const PdosTl *tl)
{
    return tl->seq == PDOS_SEQ_INTRO && is_intro(tl) && tl->v.intro.at_title != 0;
}

int pdos_intro_preselect(const PdosTl *tl)
{
    if (tl->seq != PDOS_SEQ_INTRO || !is_intro(tl) || tl->state == PDOS_TL_IDLE) {
        return PDOS_INTRO_PRE_NONE;
    }
    return tl->v.intro.pre;
}
