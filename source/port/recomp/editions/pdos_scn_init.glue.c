/*
 * pdos_scn_init.glue.c - the DOS introduction text after the setup (extension D5d; pdos_scn_init.h; SCENES 9.6; draft B
 * 9.3, Choice B11, RV2-18).  This is civ64's own part: the view's life, the core's state, the section reader.  The
 * text's making and the screen are the program's own code, recompiled from the builder's CIV.EXE and, for the PC-98's
 * screen, from that edition's (recomp/editions16.py; pdos_scn_init.spec.py).  Portable C; the w16 reads (the core's
 * names, difficulty, advances) are under CIV_OBSERVER.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_assets.h"
#include "pdos_charmap.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_draw.h"
#include "pdos_fx.h"
#include "pdos_glyph.h"
#include "pdos_rand.h"
#include "pdos_registry.h"
#include "pdos_scene.h"
#include "pdos_scn_init.h"
#include "pdos_scn_setup.h"
#include "pdos_seq.h"
#include "pdos_ui.h"
#include "w16_obs.h"

#include "../../recomp/editions/pdos_scnrc.h"

#ifdef CIV_NO_DOS
SC_NO_PROGRAM(rc_init)
#endif
#ifdef CIV_NO_PC98
SC_NO_PROGRAM(rc_init98)
SC_NO_PROGRAM(rc_init_frame98)
#endif
/*@RECOMP*/

#define ROW_INIT 27u                 /* DOS-PROFILE row 27: dialog 151, the introduction text */
#define EFFECT "border"              /* B 9.3: the ornamental border's tile choice (R:0866:260E via R:1DC4:005D) */
#define KNOWN_LAST 0x47              /* PlayerKnowsAdvance 1170:31A0: an advance >= 47h is never known */

/* the core's globals the view reads (core/gen/civ_layout.h) */
#define VA_HUMAN 0x12D84300u         /* g_humanPlayer (i16) */
#define VA_DIFFICULTY 0x12D842F6u    /* g_difficultyLevel (i16) */
#define VA_LEADERS 0x12D801DAu       /* g_leaderNames: 8 x 32 bytes */
#define VA_PLURALS 0x12D802DAu       /* g_civPluralNames: 8 x 32 bytes */
#define VA_ADVANCES 0x12D83F0Eu      /* g_civKnownAdvances: 8 x 5 words (stride 0Ah) */

typedef struct Init {
    uint8_t shown;
    uint16_t wnd;                    /* the dialog-151 window shown */
    uint32_t ordinal;                /* its border instance */
    uint8_t text[PDOS_INIT_BUF];     /* DGROUP:BA06 as drawn */
} Init;

static Init g;
static PdosInitQ g_q;
static PdosInitLogFn g_log;

void pdos_init_set_query(PdosInitQ q)
{
    g_q = q;
}

void pdos_init_set_log(PdosInitLogFn fn)
{
    g_log = fn;
}

static void set_shown(int on)
{
    if ((on != 0) != (g.shown != 0)) {
        g.shown = (uint8_t)(on != 0);
        pdos_scene_set_ready(ROW_INIT, on);
    }
    if (!on) {
        g.wnd = 0u;
    }
}

void pdos_init_reset(void)
{
    memset(&g, 0, sizeof g);
    pdos_scene_set_ready(ROW_INIT, 0);
}

void pdos_init_abandon(void)
{
    set_shown(0);
}

int pdos_init_shown(void)
{
    return g.shown;
}

uint16_t pdos_init_wnd(void)
{
    return g.shown ? g.wnd : 0u;
}

uint32_t pdos_init_ordinal(void)
{
    return g.ordinal;
}

const uint8_t *pdos_init_text(void)
{
    return g.text;
}

/* ---- the core's state ------------------------------------------------------------------------------------------ */
#if CIV_OBSERVER
static void read_name(uint32_t va, char *out)
{
    uint32_t n = w16q_read((vptr_t)va, out, PDOS_INIT_NAME);
    if (n < PDOS_INIT_NAME) {
        out[n] = '\0';
    }
    out[PDOS_INIT_NAME - 1] = '\0';
}

static int def_query(PdosInitCore *o)
{
    int ok = 1;
    int i;
    memset(o, 0, sizeof *o);
    o->human = (int16_t)w16q_rd16((vptr_t)VA_HUMAN, &ok);
    o->difficulty = (int16_t)w16q_rd16((vptr_t)VA_DIFFICULTY, &ok);
    if (!ok || o->human < 0 || o->human > 7) {
        return 0;
    }
    read_name(VA_LEADERS + 32u * (uint32_t)o->human, o->leader);
    read_name(VA_PLURALS + 32u * (uint32_t)o->human, o->plural);
    for (i = 0; i < 5; i++) {
        o->adv[i] = w16q_rd16((vptr_t)(VA_ADVANCES + 10u * (uint32_t)o->human + 2u * (uint32_t)i), &ok);
    }
    return ok;
}
#endif

static int query(PdosInitCore *o)
{
    if (g_q != NULL) {
        memset(o, 0, sizeof *o);
        return g_q(o);
    }
#if CIV_OBSERVER
    return def_query(o);
#else
    memset(o, 0, sizeof *o);
    return 0;
#endif
}

/* PlayerKnowsAdvance (1170:3190..31E1): -1 known, >= 47h or player 0 not, else bit (i mod 16) of word i / 16 */
static int knows(const PdosInitCore *o, int i)
{
    if (i >= KNOWN_LAST || o->human == 0 || i < 0) {
        return 0;
    }
    return ((o->adv[i / 16] >> (i % 16)) & 1u) != 0u;
}

/* ---- the text and the screen: O5:0657 on, and the PC-98's screen from OVL07 0837 on ---------------------------- */
#define D_HUMAN 0xD7EEu                                            /* DGROUP words the routine reads */
#define D_DIFFICULTY 0x6B86u
#define D_LEADERS 0x19A2u                                          /* pointers by civ */
#define D_PLURALS 0x1992u
#define D_TOKENS 0x30B8u                                           /* the tokens' values, pointers */
#define D_TEXT 0xBA06u
#define N_DIFFICULTY 0x7C5Cu

typedef struct InitRun {
    const PdosInitCore *core;
    int found;                                                     /* the section was there */
} InitRun;

/* the core's name folded to DOS bytes (B 10.4) */
static uint16_t name_in(ScRc *r, const char *s)
{
    uint8_t out[PDOS_INIT_NAME * 3];
    size_t n = 0u;
    while (n < PDOS_INIT_NAME && s[n] != '\0') {
        n++;
    }
    (void)pdos_fold((const uint8_t *)s, n, out, sizeof out);
    return sc_text(r, out, strlen((const char *)out));
}

/* R:1F4D:044F(section): KING.TXT's section in the text buffer, its tokens replaced, its lines prepared */
static void section_in(ScRc *r, InitRun *q, uint16_t name)
{
    const char *vals[PDOS_TOKENS];
    const uint8_t *t = NULL;
    uint32_t len = 0u;
    int i;
    if (pdos_text_section(PDOS_F_KING_TXT, (const char *)sc_mem(r, name), &t, &len) >= 0 && t != NULL) {
        sc_cat(r, r->buf, t, len);
        q->found = 1;
    }
    for (i = 0; i < PDOS_TOKENS; i++) {
        vals[i] = (const char *)sc_mem(r, (uint16_t)sc_get(r, (uint16_t)(D_TOKENS + 2 * i)));
    }
    pdos_tokens(sc_mem(r, r->buf), r->bufcap, vals);
    pdos_wrap_prepare(sc_mem(r, r->buf), r->bufcap, INIT_PREPARE);
}

static int init_calls(ScRc *r, DosCpu *c, int kind, uint32_t v)
{
    InitRun *q = (InitRun *)r->user;
    if (kind != DOSC_FAR) {
        return SC_OTHER;
    }
    switch (v) {
    case 0x0ADE22B5u:                                              /* does the player know the advance? */
        c->ax = (uint16_t)knows(q->core, (int16_t)dosc_arg(c, kind, 1u));
        break;
    case 0x1F4D044Fu:
        section_in(r, q, dosc_arg(c, kind, 0u));
        break;
    case 0x054C2D4Au:                                              /* the PC-98's frame */
        (void)sc_nested(c, rc_init_frame98, 0x054Cu, 0x2D4Au);
        break;
    case 0x000007FBu:                                              /* the portrait: none for a level unknown */
    case 0x00DC0255u:
        if (q->core->difficulty >= 0 && q->core->difficulty <= 4) {
            return SC_OTHER;
        }
        break;
    default:
        return SC_OTHER;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

static void draw(const PdosInitCore *o)
{
    PdosMach *m = pdos_mn();
    PdosRand rng;
    InitRun q;
    ScRc r;
    uint16_t h = (uint16_t)(2 * (o->human & 7));
    pdos_setup_diffs(m);                                           /* page 1 as R:01A8:08A8 left it */
    q.core = o;
    q.found = 0;
    g.text[0] = 0u;
    if (!sc_begin(&r, m, m->cur, 0, init_calls, &q)) {
        return;
    }
    r.buf = D_TEXT;
    r.bufcap = PDOS_INIT_BUF;
    sc_set(&r, D_HUMAN, o->human & 7);
    sc_set(&r, D_DIFFICULTY, o->difficulty);
    sc_set(&r, N_DIFFICULTY, o->difficulty);
    sc_set(&r, (uint16_t)(D_LEADERS + h), name_in(&r, o->leader));
    sc_set(&r, (uint16_t)(D_PLURALS + h), name_in(&r, o->plural));
    (void)sc_go(&r, rc_init, SC_DOVL, 0x0657u);                    /* up to the pointer's going, 0740 */
    memcpy(g.text, sc_mem(&r, D_TEXT), sizeof g.text);
    if (!q.found) {
        pdos_diag_note(PDOS_DIAG_FILE);                            /* no INIT section: the screen without text */
    }
    if (m->p98 != 0u) {
        sc_edition(&r, 1);
        (void)sc_go(&r, rc_init98, SC_NOVL, 0x0837u);
    } else {
        pdos_fx_rand(&rng, EFFECT, g.ordinal);
        r.rng = &rng;
        (void)sc_go(&r, rc_init, SC_DOVL, 0x0745u);
    }
    sc_end(&r);
    pdos_compose_note_n_drawn();
}

int pdos_init_sync(const PdosCore *c, uint64_t t_us, int core_point)
{
    if (g.shown && (c->dlg_intro_text != g.wnd || c->scene != PDOS_CS_SETUP)) {
        set_shown(0);                                              /* the window destroyed, or the core moved on */
    }
    if (!g.shown && core_point && c->dlg_intro_text != 0u && c->scene == PDOS_CS_SETUP) {
        PdosInitCore o;
        g.ordinal = pdos_fx_start(EFFECT);                         /* RV2-18: a sequencer step */
        if (!query(&o)) {
            memset(&o, 0, sizeof o);
            o.difficulty = -1;
            pdos_diag_note(PDOS_DIAG_SEQ);                         /* the core's state unread: names and advances
                                                                      empty, no portrait */
        }
        draw(&o);
        g.wnd = c->dlg_intro_text;
        set_shown(1);
        if (g_log != NULL) {
            g_log("init_text", "O5:0657", (int32_t)g.ordinal, t_us);
        }
    }
    return g.shown;
}
