/*
 * test_pdos_pedia.c - the DOS Civilopedia of extension D7h (present/dos/pdos_scn_pedia.c; docs/verify/BRIEF-d7.md
 * unit D7h, decision 10; docs/dos/SCENES-PLAY.md 7.13; DOS-PROFILE.md rows 11, 79..84, 99, P13..P15, T19, E11):
 *   - the listing's rules: R:2045:28F0's case-blind comparison, the cell lookups (O8:16C4 / 1790 / 17C3: the first
 *     equal byte, sign-extended), the cells of the three picture kinds and O8:16F7's clip and centring, CITYPIX2's
 *     cells (O8:0904..0973), the improvement icons (R:0D12:7045), the centres and labels (O8:06CC..06F5), the core's
 *     categories and decision 10's list positions (OnCivilopediaListSelect inverted);
 *   - the index O8:0066 on synthetic names: the selection sort over the categories (an equal name once, the first
 *     category's), the columns of 26 rows (100 or 150 wide) until x 300, MORE's next start, a press's entry, MORE and
 *     EXIT (O8:0426..0619), the index's frame on page 0;
 *   - the details of page B (O8:0BB5..1635) for an advance (requirements, allowed advances with their other
 *     requirement, units, improvements and wonders, "Allows: " erased, the human's source), an improvement, a unit
 *     (Nuclear Fission's suffix) and a terrain (its special, irrigation, mining, roads, the notes and the costs);
 *   - a run on a synthetic stream through the module: ShowCivilopediaSection (row 79 ready, the index drawn), its
 *     list dialog 130 (state INDEX while active), a press on an entry paired with the core's list item (the items
 *     copy's text, the list box's equal item), MORE, EXIT and a key (the dialog's cancel), ShowPediaEntry (page B at
 *     once without the option; the picture's cell at its place, the background 253 and its grey), the page's key
 *     (Return), its end (the index again); a terrain with page A (the option and "*DESERT"): the pointer hidden, the
 *     turn to page B, then Return; the option without "*NAME" counted; the section's end (row 79 back, the exit kind
 *     R:0238:1B44); ShowCivilopediaEntry from the research choice (dialog 130 of the entry, rows 11 and 99 ready, the
 *     N page and its DAC restored at the end, R:0238:1B44) and from the production list's help (no picture, the
 *     background 255, the exit kind NONE over an N screen); the claims of dialog 130's windows and the pedia port's
 *     bitmap; the diagnostic line.
 * OPT-GFX-PC98-05 (docs/pc98-graphics-record.md 4.11), the PC-98's OVL10: the index's rows of 8 (22 a column, 66
 * a page), its hits and MORE, its colours (D:1AE2); the PC-98's cells (1000:19FA's clip and centring at 639 x 399);
 * the details' colours; a page's ground, border and text place by category, an advance's own page B.
 * Every query is injected (PdosPediaQ): the tables, strings, pictures and sections are synthetic and hand-written,
 * the emulated memory is a table of the test's own; no DOS byte is held and no emulation runs.
 * Usage: test_pdos_pedia <gamedata> <outdir>   (neither is read)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_aplay.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_rdlg.h"
#include "../present/dos/pdos_registry.h"
#include "../present/dos/pdos_reskin.h"
#include "../present/dos/pdos_scn_news.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_scn_pedia.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_tl.h"
#include "pdos_check.h"
#include "pdos_obs.h"

/* the core's globals (pdos_scn_pedia.c) */
#define VA_OPTIONS 0x12D00064u
#define VA_HUMAN 0x12D84300u
#define VA_ADV_SOURCE 0x12D836B0u
#define VA_PLURAL 0x12D802DAu
#define VA_SECTION_IDS 0x12880000u
#define VA_SECTION_ENDS 0x1288000Au
#define VA_ENTRY_COUNT 0x12880014u
#define VA_ITEMS_COPY 0x14205222u
#define VA_PEDIA_PORT 0x142051DCu
#define RA_PROD_HELP 0x11701C69u
#define RA_RESEARCH 0x11702A23u
#define RA_ANY 0x10480390u

/* the test's own memory: the probes' arguments, the items copy's far pointers, the strings */
#define ARGS 0x30000100u
#define COPY 0x30001000u
#define STRS 0x30002000u

#define DLG_LIST 0x0130u
#define LB 0x0131u
#define DLG_ENTRY 0x0140u
#define BMP 0x0C20u

/* ---- the emulated memory ------------------------------------------------------------------------------------- */
#define NSEG 5
static const uint16_t g_sel[NSEG] = {0x1288u, 0x12D0u, 0x12D8u, 0x1420u, 0x3000u};
static uint8_t g_mem[NSEG][65536];

static uint8_t *seg_of(uint32_t vptr)
{
    int i;
    for (i = 0; i < NSEG; i++) {
        if (g_sel[i] == (uint16_t)(vptr >> 16)) {
            return g_mem[i];
        }
    }
    return NULL;
}

static uint32_t m_read(uint32_t vptr, void *dst, uint32_t n)
{
    uint8_t *s = seg_of(vptr);
    uint32_t i;
    if (s == NULL) {
        return 0u;
    }
    for (i = 0u; i < n; i++) {
        ((uint8_t *)dst)[i] = s[(vptr + i) & 0xFFFFu];
    }
    return n;
}

static void w8(uint32_t vptr, uint8_t v)
{
    seg_of(vptr)[vptr & 0xFFFFu] = v;
}

static void w16(uint32_t vptr, uint16_t v)
{
    w8(vptr, (uint8_t)(v & 0xFFu));
    w8((vptr & 0xFFFF0000u) | ((vptr + 1u) & 0xFFFFu), (uint8_t)(v >> 8));
}

static void wstr(uint32_t vptr, const char *s)
{
    size_t i;
    for (i = 0u; i <= strlen(s); i++) {
        w8((vptr & 0xFFFF0000u) | ((vptr + (uint32_t)i) & 0xFFFFu), (uint8_t)s[i]);
    }
}

/* ---- the synthetic DOS data ------------------------------------------------------------------------------------ */
static uint8_t g_adv[72 * 22];
static uint8_t g_impr[45 * 30];
static uint8_t g_unit[28 * 34];
static uint8_t g_terr[24 * 19];
static uint8_t g_rules[12 * 12];
static char g_con[PDOS_PEDIA_CONCEPTS][16];
static char g_txt[PDOS_PEDIA_TEXTS][16];
static uint8_t g_cells[72];
static uint8_t g_px[320 * 200];
static PdosPic g_pic;
static PdosPic g_pal;
static int g_many;                               /* advances 0..66 and the concepts all named (MORE) */

static void set_name(uint8_t *rec, const char *s)
{
    memcpy(rec, s, strlen(s) + 1u);
}

static void put16(uint8_t *rec, int off, int v)
{
    rec[off] = (uint8_t)(v & 0xFF);
    rec[off + 1] = (uint8_t)((v >> 8) & 0xFF);
}

static void build_data(void)
{
    static const struct {
        int i;
        const char *s;
    } TXT[] = {{0, "a"},          {1, "TITLE"},     {3, "EXIT"},      {4, "MORE"},     {5, "zzz"},
               {8, "Advance"},    {11, "Impr"},     {12, "Wonder"},   {15, "Unit"},    {18, "Terrain"},
               {19, "Concept"},   {20, "*"},        {21, "2"},        {22, "Req "},    {23, " & "},
               {24, "Allows: "},  {25, " (w "},     {26, ")"},        {27, " (v "},    {28, "]"},
               {29, " unit"},     {30, " impr"},    {31, " won"},     {32, "Allows: "}, {33, "Lib"},
               {34, "Disc"},      {35, "From "},    {36, "!"},        {37, "IReq "},   {38, "Cost "},
               {39, " sh"},       {40, "Up "},      {41, "UReq "},    {42, " +F"},     {43, "UCost "},
               {44, " r"},        {45, "Att "},     {46, "Def "},     {47, "Mov "},    {48, "F "},
               {49, "*"},         {50, " ("},       {51, "#"},        {52, " irr)"},   {53, " f"},
               {54, "P "},        {55, "0/"},       {56, " <"},       {57, "*"},       {58, " min>"},
               {59, " p"},        {60, "T "},       {61, "%"},        {62, "*"},       {63, " ["},
               {64, " rd]"},      {65, "nothing"},  {66, "n1"},       {67, "n2"},      {68, "MC "},
               {69, " mp"},       {70, "DB "},      {71, "%"}};
    int i;
    memset(g_adv, 0, sizeof g_adv);
    memset(g_impr, 0, sizeof g_impr);
    memset(g_unit, 0, sizeof g_unit);
    memset(g_terr, 0, sizeof g_terr);
    memset(g_rules, 0, sizeof g_rules);
    memset(g_con, 0, sizeof g_con);
    for (i = 0; i < PDOS_PEDIA_TEXTS; i++) {
        (void)snprintf(g_txt[i], sizeof g_txt[i], "t%d", i);
    }
    for (i = 0; i < (int)(sizeof TXT / sizeof TXT[0]); i++) {
        (void)snprintf(g_txt[TXT[i].i], sizeof g_txt[0], "%s", TXT[i].s);
    }
    for (i = 0; i < 72; i++) {
        g_adv[22 * i + 0x14] = 0xFFu;
        g_adv[22 * i + 0x15] = 0xFFu;
        g_cells[i] = (uint8_t)i;
        if (g_many && i < 0x43) {
            (void)snprintf((char *)&g_adv[22 * i], 20, "N%02d", i);
        }
    }
    for (i = 0; i < 45; i++) {
        put16(&g_impr[30 * i], 0x1C, -1);
    }
    for (i = 0; i < 28; i++) {
        put16(&g_unit[34 * i], 0x20, -1);
    }
    if (!g_many) {
        set_name(&g_adv[0], "Alpha");
        set_name(&g_adv[22], "beta");
        g_adv[22 + 0x14] = 0u;                   /* beta requires Alpha */
        set_name(&g_adv[44], "Gamma");
        g_adv[44 + 0x14] = 0u;                   /* Gamma requires Alpha and beta */
        g_adv[44 + 0x15] = 1u;
        set_name(&g_adv[66], "alpha");           /* equal to Alpha without case: listed once */
        set_name(&g_impr[30 * 1], "Wall");       /* item 2 */
        put16(&g_impr[30 * 1], 0x18, 6);
        put16(&g_impr[30 * 1], 0x1A, 1);
        put16(&g_impr[30 * 1], 0x1C, 0);
        set_name(&g_impr[30 * 24], "Wonder");    /* item 25: a wonder */
        put16(&g_impr[30 * 24], 0x1C, 0);
        set_name(&g_unit[34 * 3], "Tank");
        put16(&g_unit[34 * 3], 0x10, 3);
        put16(&g_unit[34 * 3], 0x14, 10);
        put16(&g_unit[34 * 3], 0x16, 5);
        put16(&g_unit[34 * 3], 0x18, 8);
        put16(&g_unit[34 * 3], 0x20, 0);
        set_name(&g_unit[34 * 25], "Nuke");
        put16(&g_unit[34 * 25], 0x20, 4);
        set_name(&g_terr[0], "Desert");          /* food 0, shields 1, trade 0, move 1, defence 2 */
        g_terr[0x0C] = 1u;
        g_terr[0x0D] = 2u;
        g_terr[0x0F] = 1u;
        set_name(&g_terr[19 * 12], "Oasis");     /* its special: food 3, shields 1 */
        g_terr[19 * 12 + 0x0E] = 3u;
        g_terr[19 * 12 + 0x0F] = 1u;
        put16(&g_rules[0], 0, -2);               /* irrigation + 1 (below -1: -w - 1) */
        (void)snprintf(g_con[0], sizeof g_con[0], "Anarchy");
    } else {
        for (i = 0; i < PDOS_PEDIA_CONCEPTS; i++) {
            (void)snprintf(g_con[i], sizeof g_con[i], "C%02d", i);
        }
    }
    memset(g_px, 77, sizeof g_px);
    memset(&g_pic, 0, sizeof g_pic);
    g_pic.w = 320u;
    g_pic.h = 200u;
    g_pic.px = g_px;
    memset(&g_pal, 0, sizeof g_pal);
}

static const uint8_t *q_tab(int table, uint32_t *len)
{
    switch (table) {
    case PDOS_T_ADVANCE_NAMES:
        *len = sizeof g_adv;
        return g_adv;
    case PDOS_T_IMPR_RECORDS:
        *len = sizeof g_impr;
        return g_impr;
    case PDOS_T_UNIT_RECORDS:
        *len = sizeof g_unit;
        return g_unit;
    case PDOS_T_TERRAIN_RECORDS:
        *len = sizeof g_terr;
        return g_terr;
    case PDOS_T_TERRAIN_RULES:
        *len = sizeof g_rules;
        return g_rules;
    case PDOS_T_ICONPG_ADVANCE:
        *len = 72u;
        return g_cells;
    case PDOS_T_ICONPG_UNIT:
        *len = 28u;
        return g_cells;
    case PDOS_T_ICONPG_TERRAIN:
        *len = 12u;
        return g_cells;
    default:
        *len = 0u;
        return NULL;
    }
}

static const uint8_t *q_str(int table, uint32_t i, uint32_t *len)
{
    const char *s = NULL;
    if (table == PDOS_T_PEDIA_TEXTS && i < PDOS_PEDIA_TEXTS) {
        s = g_txt[i];
    } else if (table == PDOS_T_PEDIA_CONCEPTS && i < PDOS_PEDIA_CONCEPTS) {
        s = g_con[i];
    }
    *len = s != NULL ? (uint32_t)strlen(s) : 0u;
    return (const uint8_t *)s;
}

static int g_pics;                               /* pictures asked */

static const PdosPic *q_pic(int file)
{
    g_pics++;
    if (file == PDOS_F_SP256_PAL || file == PDOS_F_ICONPG1_PAL || file == PDOS_F_ICONPGA_PAL ||
        file == PDOS_F_HILL_PAL) {
        return &g_pal;                           /* no M0: the recipes leave the DAC */
    }
    return &g_pic;
}

static int q_section(int file, const char *name, const uint8_t **text, uint32_t *len)
{
    static const char DESERT[] = "Hot sand.";
    if (file == PDOS_F_BLURB3_TXT && strcmp(name, "*DESERT") == 0) {
        *text = (const uint8_t *)DESERT;
        *len = (uint32_t)strlen(DESERT);
        return 0;
    }
    return -1;
}

static const char *g_lbs[4] = {"Nuke", "Tank", NULL, NULL};
static uint16_t g_active;

static int q_lb_count(uint16_t lb)
{
    int n = 0;
    if (lb != LB) {
        return -1;
    }
    while (n < 4 && g_lbs[n] != NULL) {
        n++;
    }
    return n;
}

static int q_lb_item(uint16_t lb, int i, char *buf, int max)
{
    if (lb != LB || i < 0 || i >= 4 || g_lbs[i] == NULL) {
        return -1;
    }
    (void)snprintf(buf, (size_t)max, "%s", g_lbs[i]);
    return (int)strlen(buf);
}

static uint16_t q_active(void)
{
    return g_active;
}

static uint16_t q_list_box(uint16_t dlg)
{
    return dlg == DLG_LIST ? LB : 0u;
}

static uint16_t g_focus;   /* the dialog whose OK 101 has the keyboard focus (0: none) */

static int q_focus_ok(uint16_t dlg)
{
    return dlg != 0u && dlg == g_focus;
}

static int q_a_size(int32_t *w, int32_t *h)     /* extension D7h2: the A canvas 640 x 480 */
{
    *w = 640;
    *h = 480;
    return 1;
}

static const PdosPediaQ g_q = {m_read,     q_pic,     q_tab,      q_str,     q_section, NULL, q_lb_count,
                               q_lb_item, q_active, q_list_box, q_focus_ok, q_a_size};

/* ---- extension D7h2: a box element under the entry page ------------------------------------------------- */
#define BOX_N_ID 0x2345u                         /* the production list's box (an N element) */
#define BOX_A_ID 0x2346u                         /* the research choice's box (an A element) */
#define BOX_INK 0x77u
static PdosSurf g_box;

static void box_put(uint16_t id, int canvas)
{
    PdosElem e;
    if (g_box.px == NULL) {
        pdos_surf_init(&g_box, 60, 30, 0);
        memset(g_box.px, BOX_INK, (size_t)g_box.stride * (size_t)g_box.h);
    }
    memset(&e, 0, sizeof e);
    e.id = id;
    e.canvas = (uint8_t)canvas;
    e.s = &g_box;
    e.x = canvas == PDOS_CV_N ? 100 : 200;
    e.y = canvas == PDOS_CV_N ? 20 : 40;
    e.k = (uint8_t)(canvas == PDOS_CV_N ? 1 : 2);
    e.opaque = 1u;
    e.visible = 1u;
    CHECK(pdos_compose_elem_set(&e) == 0, "the box element %04X set", (unsigned)id);
}

/* the box's pixels in the composed N canvas (all its elements over page 0): how many show BOX_INK */
static int box_ink_shown(void)
{
    static uint8_t px[60 * 30];
    PresentRect r = {100, 20, 160, 50};
    int i, n = 0;
    memset(px, 0, sizeof px);
    pdos_compose_n_read(r, 0x0001u, px, 60);     /* 0001h: no element has it, so every element is composed */
    for (i = 0; i < 60 * 30; i++) {
        n += px[i] == BOX_INK;
    }
    return n;
}

/* ---- the log ----------------------------------------------------------------------------------------------- */
#define LOG_MAX 64
static struct {
    char op[16];
    char dos[16];
    int32_t arg;
} g_log[LOG_MAX];
static int g_nlog;

static void log_fn(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    if (g_nlog < LOG_MAX) {
        (void)snprintf(g_log[g_nlog].op, sizeof g_log[g_nlog].op, "%s", s->op);
        (void)snprintf(g_log[g_nlog].dos, sizeof g_log[g_nlog].dos, "%s", s->dos);
        g_log[g_nlog].arg = s->arg;
        g_nlog++;
    }
}

static int logged(const char *op, int32_t arg)
{
    int i;
    for (i = 0; i < g_nlog; i++) {
        if (strcmp(g_log[i].op, op) == 0 && g_log[i].arg == arg) {
            return i + 1;
        }
    }
    return 0;
}

/* ---- the stream -------------------------------------------------------------------------------------------- */
static uint64_t g_t;

static void pin(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_pedia_on_probe(&p);
}

static void pout(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_pedia_on_probe(&p);
}

static void ev_dlg(uint16_t hwnd, uint16_t tmpl)
{
    ObsEvent e = pdos_mkevent(OBS_DLG_CREATE, hwnd, g_t += 100u);
    e.u.create.tmpl = tmpl;
    pdos_pedia_on_event(&e);
}

static void ev_destroy(uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(OBS_WND_DESTROY, hwnd, g_t += 100u);
    pdos_pedia_on_event(&e);
}

static uint8_t px0(int x, int y)
{
    const PdosSurf *s = &pdos_mn()->page[0];
    return s->px[(size_t)y * (size_t)s->stride + (size_t)x];
}

static void setup(void)
{
    int i;
    memset(g_mem, 0, sizeof g_mem);
    g_nlog = 0;
    g_active = 0u;
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
    pdos_fx_reset();
    pdos_pedia_set_query(&g_q);
    pdos_pedia_reset();
    pdos_pedia_set_log(log_fn, NULL);
    /* the core's list: sections 1..5 (advances 67, improvements 44, units 28, terrain 12, concepts 21) */
    {
        static const int16_t ENDS[5] = {67, 111, 139, 151, 172};
        for (i = 0; i < 5; i++) {
            w16(VA_SECTION_IDS + 2u * (uint32_t)i, (uint16_t)(i + 1));
            w16(VA_SECTION_ENDS + 2u * (uint32_t)i, (uint16_t)ENDS[i]);
        }
        w16(VA_ENTRY_COUNT, 172u);
    }
    w16(VA_ITEMS_COPY, (uint16_t)(COPY & 0xFFFFu));
    w16(VA_ITEMS_COPY + 2u, (uint16_t)(COPY >> 16));
    for (i = 0; i < 172; i++) {
        uint32_t sp = STRS + 16u * (uint32_t)i;
        char s[16];
        (void)snprintf(s, sizeof s, "E%d", i);
        if (i == 114) {
            (void)snprintf(s, sizeof s, "Tank");     /* units' block from 111: item 3 */
        } else if (i == 136) {
            (void)snprintf(s, sizeof s, "Nuke");     /* item 25 */
        }
        wstr(sp, s);
        w16(COPY + 4u * (uint32_t)i, (uint16_t)(sp & 0xFFFFu));
        w16(COPY + 4u * (uint32_t)i + 2u, (uint16_t)(sp >> 16));
    }
    w16(VA_HUMAN, 1u);
    w16(VA_PEDIA_PORT + 0x1Au, BMP);
    wstr(VA_PLURAL + 32u * 3u, "Romans");
}

/* ---- the listing's rules ---------------------------------------------------------------------------------- */
static const uint8_t *U(const char *s)
{
    return (const uint8_t *)s;
}

static void test_rules(void)
{
    static const uint8_t TAB[4] = {5u, 3u, 3u, 0xFFu};
    static const int16_t IDS[5] = {1, 2, 3, 4, 5};
    static const int16_t ENDS[5] = {67, 111, 139, 151, 172};
    static const int16_t IDS2[5] = {3, 0, 0, 0, 0};
    static const int16_t ENDS2[5] = {28, 28, 28, 28, 28};
    PdosPediaCell c;
    int16_t sx = 0;
    int16_t sy = 0;
    int cat = -9;
    int item = -9;
    CHECK(pdos_pedia_stricmp(U("Abc"), U("aBC")) == 0 && pdos_pedia_stricmp(U("abc"), U("abd")) < 0 &&
              pdos_pedia_stricmp(U("b"), U("A")) > 0 && pdos_pedia_stricmp(U("["), U("a")) < 0 &&
              pdos_pedia_stricmp(U("ab"), U("a")) > 0,
          "R:2045:28F0: A..Z folded to a..z only ('[' stays below 'a'), a longer name after its prefix");
    CHECK(pdos_pedia_cell(TAB, 4u, 3) == 1 && pdos_pedia_cell(TAB, 4u, 7) == -1 && pdos_pedia_cell(TAB, 4u, -1) == 3 &&
              pdos_pedia_cell(NULL, 4u, 3) == -1,
          "the cell lookup: the first equal byte (sign-extended: FFh is -1), -1 none");
    CHECK(pdos_pedia_cell_rect(0, 10, &c) && c.file == PDOS_F_ICONPG2_PIC && c.sx == 112 && c.sy == 1 && c.w == 110 &&
              c.h == 68 && c.dx == 7 && c.dy == 8,
          "advance cell 10: ICONPG2, (112, 1) 110 x 68 centred at (62, 42)");
    CHECK(!pdos_pedia_cell_rect(0, 72, &c) && !pdos_pedia_cell_rect(0, -1, &c) && !pdos_pedia_cell_rect(1, 0, &c),
          "no advance cell past ICONPG8, none for -1, none for an improvement");
    CHECK(pdos_pedia_cell_rect(2, 7, &c) && c.file == PDOS_F_ICONPGB_PIC && c.sx == 161 && c.sy == 0 && c.w == 158 &&
              c.h == 61 && c.dx == 9 && c.dy == 12,
          "unit cell 7: ICONPGB, (161, 0) 158 x 61 centred at (88, 42)");
    CHECK(pdos_pedia_cell_rect(3, 5, &c) && c.file == PDOS_F_ICONPGT1_PIC && c.sx == 215 && c.sy == 92 && c.w == 104 &&
              c.h == 77 && c.dx == 24 && c.dy == 8,
          "terrain cell 5: ICONPGT1, (215, 92), 106 wide clipped at x 319 to 104, centred at (76, 46)");
    pdos_pedia_copy_rect(10, 10, 100, 50, 20, 30, &c);
    CHECK(c.sx == 40 && c.w == 40 && c.dx == 0 && c.dy == 5 && c.h == 50,
          "O8:16F7: a centre below half the width narrows the copy to 2 cx around its middle");
    pdos_pedia_copy_rect(300, 190, 40, 20, 100, 100, &c);
    CHECK(c.w == 19 && c.h == 9, "clipped to x 319 and y 199 (%d x %d)", c.w, c.h);
    CHECK(pdos_pedia_impr_cell(2, &sx, &sy) && sx == 1 && sy == 1 && pdos_pedia_impr_cell(7, &sx, &sy) && sx == 51 &&
              sy == 51 && pdos_pedia_impr_cell(21, &sx, &sy) && sx == 201 && sy == 151 &&
              !pdos_pedia_impr_cell(1, &sx, &sy) && !pdos_pedia_impr_cell(22, &sx, &sy),
          "CITYPIX2's cells: (50 (n / 4) + 1, 50 (n & 3) + 1), n = item - 2, items 2..21");
    CHECK(pdos_pedia_bicon_rect(1, &sx, &sy) && sx == 161 && sy == 50 && !pdos_pedia_bicon_rect(22, &sx, &sy) &&
              !pdos_pedia_bicon_rect(24, &sx, &sy) && pdos_pedia_bicon_rect(25, &sx, &sy) && sx == 237 && sy == 60 &&
              pdos_pedia_bicon_rect(45, &sx, &sy) && sx == 180 && sy == 100 && !pdos_pedia_bicon_rect(0, &sx, &sy),
          "R:0D12:7045's icons: 22..24 none, the wonders three places down, from 41 in the last row");
    CHECK(pdos_pedia_centre(0, 0, 0) == 204 && pdos_pedia_centre(2, 3, 0) == 224 && pdos_pedia_centre(4, 0, 0) == 160 &&
              pdos_pedia_centre(1, 25, 0) == 160 && pdos_pedia_centre(1, 24, 0) == 204 &&
              pdos_pedia_centre(0, 0, 1) == 160,
          "the centres: CCh, E0h for a unit, A0h for a concept, a wonder or without pictures");
    CHECK(pdos_pedia_label(0, 0) == 8 && pdos_pedia_label(1, 24) == 11 && pdos_pedia_label(1, 25) == 12 &&
              pdos_pedia_label(2, 0) == 15 && pdos_pedia_label(3, 0) == 18 && pdos_pedia_label(4, 0) == 19 &&
              pdos_pedia_label(5, 0) == -1,
          "the labels' strings");
    CHECK(pdos_pedia_from_core(1, 5, &cat, &item) && cat == 0 && item == 5 && pdos_pedia_from_core(2, 3, &cat, &item) &&
              cat == 1 && item == 4 && !pdos_pedia_from_core(0, 1, &cat, &item) &&
              !pdos_pedia_from_core(6, 1, &cat, &item),
          "the core's category c + 1 and index (the improvements' index - 1)");
    CHECK(pdos_pedia_core_pos(0, 5, IDS, ENDS, 172) == 5 && pdos_pedia_core_pos(1, 4, IDS, ENDS, 172) == 70 &&
              pdos_pedia_core_pos(2, 0, IDS, ENDS, 172) == 111 && pdos_pedia_core_pos(4, 20, IDS, ENDS, 172) == 171 &&
              pdos_pedia_core_pos(4, 21, IDS, ENDS, 172) == -1 && pdos_pedia_core_pos(1, 0, IDS, ENDS, 172) == -1,
          "decision 10's position: the section's base and the item (an improvement's - 1), inside its block");
    CHECK(pdos_pedia_core_pos(2, 5, IDS2, ENDS2, 28) == 5 && pdos_pedia_core_pos(0, 1, IDS2, ENDS2, 28) == -1,
          "a section list of one (ShowCivilopediaSection(3)): its own block, no other section");
}

/* ---- the index --------------------------------------------------------------------------------------------- */
static void test_index(void)
{
    static PdosPediaIdx ix;
    static PdosMach m;
    PdosPediaData d;
    int k = -9;
    int col = 0;
    int row = 0;
    g_many = 0;
    build_data();
    pdos_pedia_set_query(&g_q);
    (void)pdos_pedia_data(&d, -1);
    pdos_pedia_index_build(&d, -1, 0, &ix);
    CHECK(ix.n == 9 && ix.count == 9 && !ix.more && ix.width == 100 && strcmp((const char *)ix.name[0], "Alpha") == 0 &&
              ix.icat[0] == 0 && ix.item[0] == 0 && strcmp((const char *)ix.name[1], "Anarchy") == 0 &&
              ix.icat[1] == 4 && strcmp((const char *)ix.name[2], "beta") == 0 &&
              strcmp((const char *)ix.name[3], "Desert") == 0 && ix.icat[3] == 3 &&
              strcmp((const char *)ix.name[5], "Nuke") == 0 && ix.item[5] == 25 &&
              strcmp((const char *)ix.name[6], "Tank") == 0 && ix.icat[6] == 2 && ix.item[6] == 3 &&
              strcmp((const char *)ix.name[8], "Wonder") == 0 && ix.icat[8] == 1 && ix.item[8] == 25 &&
              ix.x[8] == 10 && ix.y[8] == 16 + 7 * 8,
          "the complete index: 9 names without case in order, alpha once (Alpha's), Oasis (terrain 12) not listed, "
          "rows of 7 from (10, 16) (%d)", ix.n);
    pdos_pedia_index_build(&d, 1, 0, &ix);
    CHECK(ix.n == 2 && ix.width == 150 && ix.item[0] == 2 && ix.item[1] == 25,
          "the improvements: Wall, Wonder; columns of 150");
    CHECK(pdos_pedia_index_at(100, 10, 16, &col, &row) == 0 && pdos_pedia_index_at(100, 115, 30, &col, &row) == 28 &&
              col == 1 && row == 2 && pdos_pedia_index_at(150, 9, 20, &col, &row) == 0 && col == 0 &&
              pdos_pedia_index_at(100, 50, 10, &col, &row) == -1 && row == -1,
          "a press's column (x - 10) / width (towards zero) and row (y - 16) / 7, -1 above y 16");
    pdos_pedia_index_build(&d, -1, 0, &ix);
    CHECK(pdos_pedia_index_hit(&ix, 0, 20, 20, &k) == PDOS_PEDIA_HIT_ENTRY && k == 0 &&
              pdos_pedia_index_hit(&ix, 0, 20, 16 + 7 * 8 + 3, &k) == PDOS_PEDIA_HIT_ENTRY && k == 8 &&
              pdos_pedia_index_hit(&ix, 0, 20, 16 + 7 * 9, &k) == PDOS_PEDIA_HIT_NONE && k == -1 &&
              pdos_pedia_index_hit(&ix, 0, 5, 4, &k) == PDOS_PEDIA_HIT_MORE &&
              pdos_pedia_index_hit(&ix, 0, 290, 4, &k) == PDOS_PEDIA_HIT_EXIT &&
              pdos_pedia_index_hit(&ix, 1, 20, 20, &k) == PDOS_PEDIA_HIT_EXIT,
          "the hits: an entry drawn, nothing below the last, MORE in column 0 above y 16, EXIT in the others, the "
          "right button EXIT");
    pdos_mach_init(&m);
    pdos_pedia_index_draw(&m, &d, &ix);
    CHECK(m.page[0].px[0] == 14u && m.page[0].px[2 * 320 + 60] == 15u && m.page[0].px[10 * 320 + 259] == 15u &&
              m.page[0].px[2 * 320 + 260] == 14u && m.page[0].px[14 * 320 + 2] == 15u &&
              m.page[0].px[197 * 320 + 317] == 15u && m.page[0].px[198 * 320 + 318] == 14u,
          "the index's frame: the screen in 14, the title bar (60, 2, 200, 9) and the list (2, 14, 316, 184) in 15");
    pdos_mach_free(&m);
    g_many = 1;
    build_data();
    (void)pdos_pedia_data(&d, -1);
    pdos_pedia_index_build(&d, -1, 0, &ix);
    CHECK(ix.n == 78 && ix.count == 78 && ix.more && pdos_pedia_index_next(&ix) == 78 && ix.x[26] == 110 &&
              ix.y[26] == 16 && ix.y[25] == 16 + 7 * 25 && ix.x[77] == 210,
          "88 names: three columns of 26 (a row below y 192 starts the next), MORE's next start 78 (%d, %d)", ix.n,
          ix.count);
    pdos_pedia_index_build(&d, -1, 78, &ix);
    CHECK(ix.n == 10 && ix.count == 88 && !ix.more && pdos_pedia_index_next(&ix) == 0 && ix.x[0] == 10 &&
              ix.y[0] == 16 && strcmp((const char *)ix.name[0], "N57") == 0,
          "from entry 78: the last 10 from the top (C00..C20 sort before N00), MORE back to 0 (%d)", ix.n);
    g_many = 0;
    build_data();
}

/* OPT-GFX-PC98-05: OVL10 1000:007C, 0628, 0DA0, 19FA and the details' colours */
static uint8_t px98(const PdosMach *m, int x, int y)
{
    return m->page[0].px[(size_t)y * (size_t)m->page[0].stride + (size_t)x];
}

static void test_p98(void)
{
    static PdosPediaIdx ix;
    static PdosMach m;
    static PdosPediaPage pg;
    PdosPediaData d;
    PdosPediaCell c;
    PdosRand r;
    uint8_t iface[48];
    int k = -9;
    g_many = 1;
    build_data();
    pdos_pedia_set_query(&g_q);
    (void)pdos_pedia_data(&d, -1);
    pdos_pedia_index_build98(&d, -1, 0, &ix);
    CHECK(ix.p98 && ix.n == 66 && ix.more && ix.y[1] == 24 && ix.y[21] == 16 + 8 * 21 && ix.x[22] == 110 &&
              ix.y[22] == 16 && ix.x[65] == 210 && pdos_pedia_index_next(&ix) == 66,
          "1000:007C: rows of 8 (16 PC-98 pixels) from y 16, 22 a column, three columns: 66, MORE to 66 (%d)", ix.n);
    CHECK(pdos_pedia_index_hit(&ix, 0, 20, 16 + 8 * 21 + 3, &k) == PDOS_PEDIA_HIT_ENTRY && k == 21 &&
              pdos_pedia_index_hit(&ix, 0, 115, 16 + 8 * 2 + 1, &k) == PDOS_PEDIA_HIT_ENTRY && k == 24 &&
              pdos_pedia_index_hit(&ix, 0, 5, 4, &k) == PDOS_PEDIA_HIT_MORE,
          "1000:05AB..061A: row (y - 16) / 8, entry 22 column + row; MORE above y 16 in column 0");
    pdos_pedia_index_build98(&d, -1, 66, &ix);
    CHECK(ix.n == 22 && ix.count == 88 && !ix.more && pdos_pedia_index_next(&ix) == 0,
          "from entry 66: the last 22, MORE back to 0");
    pdos_pedia_index_build98(&d, 1, 0, &ix);
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    pdos_pedia_index_draw(&m, &d, &ix);
    CHECK(m.page[0].w == 640 && px98(&m, 0, 0) == 5u && px98(&m, 120, 4) == 13u && px98(&m, 519, 21) == 13u &&
              px98(&m, 520, 4) == 5u && px98(&m, 4, 28) == 13u && px98(&m, 635, 395) == 13u &&
              px98(&m, 636, 396) == 5u,
          "1000:0099..0137: the screen in 5, the title bar and the list in 13 (D:1AE2 of 14 and 15)");
    CHECK(pdos_pedia_cell_rect98(0, 10, &c) && strcmp(c.name98, "ICONPG2.PIC") == 0 && c.sx == 224 && c.sy == 2 &&
              c.w == 220 && c.h == 136 && c.dx == 14 && c.dy == 16,
          "1000:06FA..07A0: an advance's cell 222 x 138 at +2, 220 x 136 centred at (124, 84): (14, 16)");
    CHECK(pdos_pedia_cell_rect98(0, 2, &c) && c.sx == 446 && c.w == 193 && c.dx == 28,
          "1000:19FA: clipped at x 639 (446 + 193), centred");
    CHECK(pdos_pedia_cell_rect98(2, 7, &c) && strcmp(c.name98, "ICONPGB.PIC") == 0 && c.sx == 324 && c.sy == 0 &&
              c.w == 315 && c.h == 122 && c.dx == 19 && c.dy == 23,
          "a unit's cell 320 x 122 at +4, clipped, centred at (176, 84)");
    CHECK(pdos_pedia_cell_rect98(3, 5, &c) && strcmp(c.name98, "ICONPGT1.PIC") == 0 && c.sx == 430 && c.sy == 184 &&
              c.w == 209 && c.h == 154 && c.dx == 48 && c.dy == 15,
          "a terrain's cell 214 x 174 at (+2, +10), centred at (152, 92)");
    CHECK(!pdos_pedia_cell_rect98(0, 72, &c) && !pdos_pedia_cell_rect98(1, 0, &c) && !pdos_pedia_cell_rect98(0, -1, &c),
          "no cell past the pictures, for an improvement or -1");
    CHECK(pdos_pedia_colour98(0, 12u) == 0u && pdos_pedia_colour98(1, 12u) == 4u && pdos_pedia_colour98(3, 12u) == 4u &&
              pdos_pedia_colour98(0, 7u) == 2u && pdos_pedia_colour98(2, 0u) == 11u &&
              pdos_pedia_colour98(3, 0u) == 0u && pdos_pedia_colour98(0, 9u) == 9u && pdos_pedia_colour98(0, 13u) == 13u,
          "the details' colours: 12 -> 0 (an advance's units) or 4, 7 -> 2, a unit's moves 11, the others kept");
    memset(iface, 0, sizeof iface);
    pdos_fx_rand(&r, "border", 0u);
    pdos_pedia_page_base(&m, &d, 3, 0, 0, 0, iface, &r, &pg);
    CHECK(pg.p98 && pg.bg == 13u && pg.text_c == 0u && pg.text_y == 86 && px98(&m, 0, 0) == 13u &&
              px98(&m, 3, 3) == 15u && px98(&m, 4, 4) == 15u && px98(&m, 5, 5) == 13u && px98(&m, 6, 6) == 15u &&
              px98(&m, 7, 7) == 13u && px98(&m, 637, 397) == 15u && px98(&m, 638, 398) == 13u,
          "1000:0C45: a terrain's ground 13, text 0 from y 86 (172); 154C:2D4A's frames at 3, 4 and 6 in 15");
    pdos_pedia_page_base(&m, &d, 0, 0, 1, 0, iface, &r, &pg);
    CHECK(pg.p98 && pg.bg == 0u && pg.text_c == 15u && pg.text_y == 80 && !pg.nopic && px98(&m, 8, 8) == 0u,
          "1000:0751: an advance's ground 0, text 15 from y 80 (160); the pictures always (1000:0661)");
    pdos_pedia_page_b(&m, &d, &pg);
    CHECK(px98(&m, 10, 10) == 13u && px98(&m, 629, 389) == 13u && px98(&m, 630, 390) == 0u && px98(&m, 6, 6) == 15u,
          "1000:0DA0: an advance's page B over (10, 10, 620, 380) in 13");
    pdos_mach_free(&m);
    g_many = 0;
    build_data();
}

/* ---- the details ------------------------------------------------------------------------------------------- */
static PdosPediaLine g_ln[PDOS_PEDIA_LINES];

static int line_is(int i, int kind, int x, int y, int colour, const char *text)
{
    const PdosPediaLine *l = &g_ln[i];
    return l->kind == kind && l->x == x && l->y == y && l->colour == colour &&
           (text == NULL || strcmp((const char *)l->text, text) == 0);
}

static void test_details(void)
{
    PdosPediaData d;
    int n;
    build_data();
    pdos_pedia_set_query(&g_q);
    (void)pdos_pedia_data(&d, -1);
    d.human = 1;
    d.source = 0;
    n = pdos_pedia_details(&d, 0, 0, 76, 204, 253u, g_ln, PDOS_PEDIA_LINES);
    CHECK(n == 11 && line_is(0, PDOS_PL_TEXT, 32, 84, 1, "") && line_is(1, PDOS_PL_TEXT, 32, 100, 1, "Allows: ") &&
              line_is(2, PDOS_PL_TEXT, 40, 108, 9, "beta") && line_is(3, PDOS_PL_TEXT, 40, 116, 9, "Gamma (w beta)") &&
              g_ln[4].kind == PDOS_PL_SHAPE && g_ln[4].x == 40 && g_ln[4].y == 124 && g_ln[4].arg == 0x40 + 32 + 3 &&
              line_is(5, PDOS_PL_TEXT, 60, 128, 12, "Tank unit") && g_ln[6].kind == PDOS_PL_BICON &&
              g_ln[6].y == 138 && g_ln[6].arg == 2 && line_is(7, PDOS_PL_TEXT, 60, 140, 2, "Wall impr") &&
              g_ln[8].arg == 25 && line_is(9, PDOS_PL_TEXT, 60, 152, 2, "Wonder won") &&
              line_is(10, PDOS_PL_CENTRED, 204, 48, 7, "Disc"),
          "Alpha's details: no requirement, the advances it allows (Gamma with its other one), the human's unit "
          "shape D4CE[64 + 32 h + j], the improvement and the wonder with their icons, Discovered at (cx, 48) (%d)", n);
    d.source = 3;
    (void)snprintf((char *)d.source_name, sizeof d.source_name, "Romans");
    n = pdos_pedia_details(&d, 0, 2, 76, 204, 253u, g_ln, PDOS_PEDIA_LINES);
    CHECK(n == 4 && line_is(0, PDOS_PL_TEXT, 32, 84, 1, "Req Alpha & beta") &&
              line_is(2, PDOS_PL_TEXT, 32, 100, 253, "Allows: ") &&
              line_is(3, PDOS_PL_CENTRED, 204, 48, 7, "From Romans!"),
          "Gamma: both requirements; nothing allowed: \"Allows: \" written again in the background (O8:0E6F); taken "
          "from the civilization's plural (%d)", n);
    d.source = -2;
    n = pdos_pedia_details(&d, 0, 1, 76, 204, 253u, g_ln, PDOS_PEDIA_LINES);
    CHECK(n >= 3 && line_is(0, PDOS_PL_TEXT, 32, 84, 1, "Req Alpha") &&
              line_is(2, PDOS_PL_TEXT, 40, 108, 9, "Gamma (v Alpha]") &&
              line_is(n - 1, PDOS_PL_CENTRED, 204, 48, 7, "Lib"),
          "beta: allows Gamma as its second requirement (with the first, O8:0D1B..0D55); the Great Library");
    n = pdos_pedia_details(&d, 1, 2, 84, 204, 253u, g_ln, PDOS_PEDIA_LINES);
    CHECK(n == 3 && line_is(0, PDOS_PL_TEXT, 12, 84, 9, "IReq Alpha") &&
              line_is(1, PDOS_PL_TEXT, 12, 92, 9, "Cost 60 sh") && line_is(2, PDOS_PL_TEXT, 12, 100, 12, "Up 1"),
          "the Wall: its advance, 10 x its cost, its upkeep (%d)", n);
    n = pdos_pedia_details(&d, 2, 3, 84, 224, 253u, g_ln, PDOS_PEDIA_LINES);
    CHECK(n == 5 && line_is(0, PDOS_PL_TEXT, 100, 84, 9, "UReq Alpha") &&
              line_is(1, PDOS_PL_TEXT, 100, 92, 9, "UCost 80 r") && line_is(2, PDOS_PL_TEXT, 100, 100, 12, "Att 10") &&
              line_is(3, PDOS_PL_TEXT, 100, 108, 12, "Def 5") && line_is(4, PDOS_PL_TEXT, 100, 116, 0, "Mov 3"),
          "the Tank: advance, cost, attack, defence, movement (%d)", n);
    n = pdos_pedia_details(&d, 2, 25, 84, 224, 253u, g_ln, PDOS_PEDIA_LINES);
    CHECK(n == 5 && strncmp((const char *)g_ln[0].text, "UReq ", 5) == 0 &&
              strcmp((const char *)g_ln[0].text + strlen((const char *)g_ln[0].text) - 3, " +F") == 0,
          "unit 25 adds \" and Nuclear Fission\"'s string (O8:1062..1074)");
    n = pdos_pedia_details(&d, 3, 0, 84, 204, 253u, g_ln, PDOS_PEDIA_LINES);
    CHECK(n == 12 && line_is(0, PDOS_PL_TEXT, 12, 84, 1, "Desert") &&
              line_is(1, PDOS_PL_TEXT, 16, 92, 9, "F 0 (1 irr) f") && line_is(2, PDOS_PL_TEXT, 16, 100, 9, "P 1 p") &&
              line_is(3, PDOS_PL_TEXT, 16, 108, 9, "T 0 [1 rd]") && line_is(4, PDOS_PL_TEXT, 12, 120, 1, "Oasis") &&
              line_is(5, PDOS_PL_TEXT, 16, 128, 9, "F 3* (4# irr) f") && line_is(8, PDOS_PL_TEXT, 16, 156, 9, "n1") &&
              line_is(9, PDOS_PL_TEXT, 16, 164, 9, "n2") && line_is(10, PDOS_PL_TEXT, 12, 176, 12, "MC 1 mp") &&
              line_is(11, PDOS_PL_TEXT, 12, 184, 12, "DB 0%"),
          "the Desert and its special: food with irrigation (- w - 1), shields, trade with roads (terrain 0..2), "
          "the notes, the movement cost and 50 d - 100 percent (%d)", n);
    CHECK(pdos_pedia_details(&d, 4, 0, 84, 160, 253u, g_ln, PDOS_PEDIA_LINES) == 0 &&
              pdos_pedia_details(&d, 0, 0, 76, 204, 253u, g_ln, 3) == 3,
          "a concept has no details; the lines stop at the room");
}

/* ---- a run ------------------------------------------------------------------------------------------------- */
static void entry_args(int category, int index)
{
    w16(ARGS + 8u, (uint16_t)category);               /* ShowPediaEntry(window, rect, category, index, title) */
    w16(ARGS + 10u, (uint16_t)index);
}

static void test_run(void)
{
    PdosRdIn in;
    PdosShadowRes res;
    uint16_t dlg = 0u;
    const PdosPediaDiag *dg;
    PdosMach *m;
    uint32_t covers0;                            /* extension D7h2 */
    int i;
    int same;
    build_data();
    setup();
    m = pdos_mn();
    /* the section: Civilopedia > Military Units, ShowCivilopediaSection(3) */
    w16(ARGS, 3u);
    pin(OBS_P_ShowCivilopediaSection, RA_ANY);
    dg = pdos_pedia_diag();
    CHECK(dg->indexes == 1u && pdos_scene_is_ready(79) && pdos_pedia_state(&dlg) == PDOS_PEDIA_S_WAIT && dlg == 0u &&
              pdos_pedia_shown() && logged("pedia_index", 2) != 0 && px0(0, 0) == 14u && px0(100, 100) == 15u,
          "ShowCivilopediaSection(3): DOS's units index drawn, row 79 ready, no list dialog yet");
    ev_dlg(DLG_LIST, 130u);
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_WAIT && dlg == DLG_LIST, "its dialog 130, not active yet");
    g_active = DLG_LIST;
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_INDEX, "active: the index's input (I-pedia READY)");
    pdos_pedia_decide(1, 0u, 0, 20, 18, g_t, &in);
    CHECK(in.act == PDOS_RDV_PICK && in.k == 0 && in.dlg == DLG_LIST && logged("pedia_pick", 0) != 0,
          "a press on entry 0 (Nuke, unit 25): the core's list item of position 136 (\"Nuke\"), the list box's item 0");
    pdos_pedia_decide(1, 0u, 0, 20, 25, g_t, &in);
    CHECK(in.act == PDOS_RDV_PICK && in.k == 1, "entry 1 (Tank, position 114): list item 1");
    g_lbs[1] = "Other";
    pdos_pedia_decide(1, 0u, 0, 20, 25, g_t, &in);
    CHECK(in.act == PDOS_RDV_NONE && pdos_pedia_diag()->pick_none == 1u,
          "the list without the entry's text: nothing (counted)");
    g_lbs[1] = "Tank";
    pdos_pedia_decide(1, 0u, 0, 20, 100, g_t, &in);
    CHECK(in.act == PDOS_RDV_NONE, "a place without an entry: nothing (DOS draws the index again)");
    pdos_pedia_decide(1, 0u, 0, 5, 4, g_t, &in);
    CHECK(in.act == PDOS_RDV_NONE && pdos_pedia_diag()->mores == 1u && pdos_pedia_diag()->indexes == 2u,
          "MORE: the index drawn again from 0 (a view action)");
    pdos_pedia_decide(1, 0u, 0, 290, 4, g_t, &in);
    CHECK(in.act == PDOS_RDV_ESCAPE && in.dlg == DLG_LIST, "EXIT: the list dialog's cancel");
    pdos_pedia_decide(1, 0u, 1, 20, 18, g_t, &in);
    CHECK(in.act == PDOS_RDV_ESCAPE, "the right button: EXIT");
    pdos_pedia_decide(0, 'X', 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_ESCAPE && pdos_pedia_diag()->exits == 3u, "any key: EXIT (DOS's mouse mode)");
    /* the pick: the list dialog ends, ShowPediaEntry(units, Tank) */
    ev_destroy(DLG_LIST);
    g_active = 0u;
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_WAIT, "the list dialog gone: not ready");
    entry_args(3, 3);
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_PAGE && !pdos_pedia_pointer_hidden() && px0(50, 40) == 77u &&
              px0(150, 150) == 253u && m->dac.v[253][0] == 61u && m->dac.v[253][2] == 61u &&
              pdos_pedia_diag()->pages_b == 1u && logged("pedia_page", 201) != 0,
          "the Tank's page without the option: page B at once, its cell at (9, 12), the background 253 grey (61)");
    pdos_pedia_decide(0, 'X', 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_RETURN, "a key: Return (the core's continue)");
    pdos_pedia_decide(1, 0u, 1, 10, 10, g_t, &in);
    CHECK(in.act == PDOS_RDV_RETURN, "the right button: Return too");
    pdos_pedia_decide(2, 0u, 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_NONE, "a release: nothing");
    CHECK(pdos_pedia_claim(PDOS_SK_BITMAP, BMP, 512, 320, PDOS_RS_DOS, &res) && res.res == PDOS_RES_MAP &&
              !pdos_pedia_claim(PDOS_SK_BITMAP, 0x0C21u, 512, 320, PDOS_RS_DOS, &res) &&
              !pdos_pedia_claim(PDOS_SK_BITMAP, BMP, 512, 320, PDOS_RS_WIN, &res),
          "the pedia port's bitmap claimed at the device resolution during the page (DOS rules only)");
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_WAIT && pdos_pedia_diag()->indexes == 3u && px0(0, 0) == 14u &&
              !pdos_pedia_claim(PDOS_SK_BITMAP, BMP, 512, 320, PDOS_RS_DOS, &res),
          "the page's end: the index again (O8:0000), the bitmap no longer claimed");
    ev_dlg(DLG_LIST, 130u);
    CHECK(pdos_pedia_claim(PDOS_SK_WINDOW, DLG_LIST, 512, 320, PDOS_RS_DOS, &res) && res.res == PDOS_RES_LOGICAL &&
              res.w == 320 && !pdos_pedia_claim(PDOS_SK_WINDOW, 0x0999u, 512, 320, PDOS_RS_DOS, &res),
          "dialog 130 claimed at the logical size; another window not");
    /* a terrain with the option and "*DESERT": page A, the turn, page B */
    w16(VA_OPTIONS, 0x40u);
    entry_args(4, 0);
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_TURN && pdos_pedia_pointer_hidden() &&
              pdos_pedia_diag()->pages_a == 1u,
          "the Desert with the option: page A, the pointer hidden, the core's single wait (TURN)");
    pdos_pedia_decide(0, 'X', 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_NONE && pdos_pedia_state(&dlg) == PDOS_PEDIA_S_PAGE && !pdos_pedia_pointer_hidden() &&
              pdos_pedia_diag()->turns == 1u && pdos_pedia_diag()->pages_b == 2u,
          "its first key: DOS's page B (a view action), the pointer shown");
    pdos_pedia_decide(0, 'X', 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_RETURN, "the next key: Return");
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    entry_args(1, 1);
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_PAGE && pdos_pedia_diag()->skip_a == 1u,
          "beta with the option but no \"*BETA\": page B at once, the core's extra wait counted");
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    w16(VA_OPTIONS, 0u);
    ev_destroy(DLG_LIST);
    pout(OBS_P_ShowCivilopediaSection, RA_ANY);
    CHECK(!pdos_scene_is_ready(79) && pdos_pedia_state(&dlg) == PDOS_PEDIA_S_OFF &&
              pdos_fx_exit_pending() == PDOS_EXIT_1B44 && logged("pedia_end", PDOS_EXIT_1B44) != 0 &&
              !pdos_pedia_claim(PDOS_SK_WINDOW, DLG_LIST, 512, 320, PDOS_RS_DOS, &res),
          "the section's end: row 79 as before, the exit kind R:0238:1B44 (O8:0053), nothing claimed");
    /* Alt+H on the research choice: ShowCivilopediaEntry(advance 1, 0) */
    pdos_fx_reset();
    pdos_compose_note_n_drawn();
    memset(m->page[0].px, 9, PDOS_PAGE_BYTES);
    m->dac.v[253][0] = 5u;
    pin(OBS_P_ShowCivilopediaEntry, RA_RESEARCH);
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_WAIT && pdos_pedia_shown(), "the entry before its page: not ready");
    ev_dlg(DLG_ENTRY, 130u);
    entry_args(1, 1);
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_PAGE && dlg == DLG_ENTRY && pdos_scene_is_ready(11) &&
              pdos_scene_is_ready(99) && px0(150, 150) == 253u &&
              pdos_pedia_claim(PDOS_SK_WINDOW, DLG_ENTRY, 512, 320, PDOS_RS_DOS, &res),
          "its page (beta): the entry's dialog 130, rows 11 and 99 ready, its window claimed");
    pdos_pedia_decide(0, 'X', 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_RETURN && in.dlg == DLG_ENTRY, "a key: Return");
    pdos_pedia_decide(0, 0x0Du, 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_PASS && in.dlg == DLG_ENTRY && pdos_pedia_diag()->passes == 1u,
          "Return: passed (RunPediaModalLoop's WM_CHAR 0Dh, the core's continue already)");
    pdos_pedia_decide(0, 0x20u, 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_RETURN, "Space while the OK has no focus: Return (Space would not continue the core)");
    g_focus = DLG_LIST;
    pdos_pedia_decide(0, 0x20u, 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_RETURN, "Space while another dialog's OK has the focus: Return");
    g_focus = DLG_ENTRY;
    pdos_pedia_decide(0, 0x20u, 0, 0, 0, g_t, &in);
    CHECK(in.act == PDOS_RDV_PASS && pdos_pedia_diag()->passes == 2u,
          "Space while the page's OK 101 has the focus: passed (its BN_CLICKED, command 65h)");
    pdos_pedia_decide(1, 0u, 0, 10, 10, g_t, &in);
    CHECK(in.act == PDOS_RDV_RETURN, "a button with the OK focused: still Return (no button passes)");
    g_focus = 0u;
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    pout(OBS_P_ShowCivilopediaEntry, RA_RESEARCH);
    same = 1;
    for (i = 0; i < (int)PDOS_PAGE_BYTES; i++) {
        same &= m->page[0].px[i] == 9u;
    }
    CHECK(same && m->dac.v[253][0] == 5u && !pdos_scene_is_ready(11) && !pdos_scene_is_ready(99) &&
              pdos_fx_exit_pending() == PDOS_EXIT_1B44 && pdos_pedia_diag()->restores == 1u &&
              pdos_pedia_state(&dlg) == PDOS_PEDIA_S_OFF,
          "the entry's end: the N page and its DAC as before, rows 11 and 99 back, the exit kind R:0238:1B44");
    /* the production list's help over the city screen (an N screen) */
    pdos_compose_reset();
    pdos_fx_reset();
    m = pdos_mn();
    box_put(BOX_N_ID, PDOS_CV_N);                /* extension D7h2: the production list's box, open under the help */
    box_put(BOX_A_ID, PDOS_CV_A);
    CHECK(box_ink_shown() == 60 * 30 && pdos_compose_elem_count(PDOS_CV_N) == 1 &&
              pdos_compose_elem_count(PDOS_CV_A) == 1,
          "D7h2: the production list's box shown before its help (%d of %d pixels)", box_ink_shown(), 60 * 30);
    covers0 = pdos_pedia_diag()->covers;           /* the research choice's entry above covered once */
    pin(OBS_P_ShowCivilopediaEntry, RA_PROD_HELP);
    entry_args(3, 3);
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    CHECK(px0(150, 150) == 0xFFu && px0(50, 40) == 0xFFu && pdos_pedia_diag()->nopic == 1u,
          "the production help's page: no picture, the background 255 (DGROUP:3C62)");
    CHECK(box_ink_shown() == 0 && pdos_compose_elem_count(PDOS_CV_N) == 2 && pdos_compose_elem_count(PDOS_CV_A) == 2 &&
              pdos_pedia_diag()->covers == covers0 + 1u,
          "D7h2: the page above the box on both canvases: no box pixel shown (%d), the covers %04X and %04X set "
          "(elements N %d A %d, covers %u)",
          box_ink_shown(), (unsigned)PDOS_PEDIA_COVER_N_ID, (unsigned)PDOS_PEDIA_COVER_A_ID,
          pdos_compose_elem_count(PDOS_CV_N), pdos_compose_elem_count(PDOS_CV_A), (unsigned)pdos_pedia_diag()->covers);
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    pout(OBS_P_ShowCivilopediaEntry, RA_PROD_HELP);
    CHECK(pdos_fx_exit_pending() == PDOS_EXIT_NONE && logged("pedia_end", PDOS_EXIT_NONE) != 0,
          "its end over the N city screen: the exit kind NONE (R:0866:25D7 redraws)");
    CHECK(box_ink_shown() == 60 * 30 && pdos_compose_elem_count(PDOS_CV_N) == 1 &&
              pdos_compose_elem_count(PDOS_CV_A) == 1 && pdos_pedia_diag()->covers == covers0 + 1u,
          "D7h2: the entry's end: the covers gone, the box shown again unchanged (%d pixels; elements N %d A %d)",
          box_ink_shown(), pdos_compose_elem_count(PDOS_CV_N), pdos_compose_elem_count(PDOS_CV_A));
    pdos_compose_elem_remove(BOX_N_ID, PDOS_CV_N);
    pdos_compose_elem_remove(BOX_A_ID, PDOS_CV_A);
    pdos_surf_free(&g_box);
    {
        /* D7h2: the covers' private ids apart from the other private element ids (PDOS_R_*, D7n's, D7i's) */
        static const uint16_t OTHERS[] = {PDOS_R_BAR_ID,      PDOS_R_COVER_ID,   PDOS_R_HELD_ID,
                                          PDOS_APLAY_NUKE_ID, PDOS_NEWS_STRIP_ID, PDOS_NEWS_EDGE_ID,
                                          PDOS_NEWS_BOX_ID};
        int k, apart = PDOS_PEDIA_COVER_N_ID != PDOS_PEDIA_COVER_A_ID;
        for (k = 0; k < (int)(sizeof OTHERS / sizeof OTHERS[0]); k++) {
            apart &= OTHERS[k] != PDOS_PEDIA_COVER_N_ID && OTHERS[k] != PDOS_PEDIA_COVER_A_ID;
        }
        for (k = 0; k <= 7; k++) {
            apart &= PDOS_R_DROP_ID + k != PDOS_PEDIA_COVER_N_ID && PDOS_R_DROP_ID + k != PDOS_PEDIA_COVER_A_ID;
        }
        CHECK(apart, "D7h2: the covers' ids %04X and %04X differ from each other and from the other private ids",
              (unsigned)PDOS_PEDIA_COVER_N_ID, (unsigned)PDOS_PEDIA_COVER_A_ID);
    }
    CHECK(strncmp(pdos_pedia_diag_line(), "pedia indexes 5 pages 5 pages_a 1 pages_b 5 turns 1 picks 2 pick_none 1 "
                                          "mores 1 exits 3 passes 2 nopic 1 ",
                  105) == 0 &&
              strstr(pdos_pedia_diag_line(), " unread 0") != NULL,
          "the diagnostic line: %s", pdos_pedia_diag_line());
    /* a section number outside 0..5 */
    w16(ARGS, 9u);
    pin(OBS_P_ShowCivilopediaSection, RA_ANY);
    CHECK(pdos_pedia_state(&dlg) == PDOS_PEDIA_S_OFF && pdos_pedia_diag()->unread == 1u,
          "ShowCivilopediaSection(9): nothing shown, counted");
}

/* extension D7h3: the scene stack as pdos_profile.c drives it (the push before the module's entry, the module's
   exit before the pop) */
static void spin(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_ENTER, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_scene_on_probe(&p);
    pdos_pedia_on_probe(&p);
}

static void spout(uint16_t id, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(id, OBS_EXIT, ra, g_t += 100u);
    p.arg_base = ARGS;
    pdos_pedia_on_probe(&p);
    pdos_scene_on_probe(&p);
}

/* extension D7h3 (D7h2's finding 1): an entry over a ready N row keeps the N frame from its opening; over no N row
   (the research choice's A canvas) or an N row not ready, rows 99 and 11 wait for the page as before */
static void test_hold(void)
{
    ObsProbe s;
    setup();
    pdos_compose_note_n_drawn();                 /* past pdos_compose_kind's item 1 (nothing drawn yet) */
    spin(OBS_P_ShowCivilopediaEntry, RA_RESEARCH);
    CHECK(pdos_scene_depth() == 1 && !pdos_scene_is_ready(99) && !pdos_scene_is_ready(11) &&
              pdos_compose_kind() == PDOS_FRAME_A && pdos_pedia_diag()->holds == 0u,
          "D7h3: an entry over no N row: rows 99 and 11 not ready before the page, the A frame (holds %u)",
          (unsigned)pdos_pedia_diag()->holds);
    spout(OBS_P_ShowCivilopediaEntry, RA_RESEARCH);
    s = pdos_mkprobe(OBS_P_ShowCivilopediaSection, OBS_ENTER, RA_ANY, g_t += 100u);
    pdos_scene_on_probe(&s);                     /* row 79, an N row (the index below) */
    pdos_scene_set_ready(79, 1);
    CHECK(pdos_scene_depth() == 1 && pdos_compose_kind() == PDOS_FRAME_N, "D7h3: the N row 79 ready: the N frame");
    spin(OBS_P_ShowCivilopediaEntry, RA_PROD_HELP);
    CHECK(pdos_scene_depth() == 2 && pdos_scene_is_ready(99) && pdos_scene_is_ready(11) &&
              pdos_compose_kind() == PDOS_FRAME_N && pdos_pedia_diag()->holds == 1u &&
              pdos_pedia_state(NULL) == PDOS_PEDIA_S_WAIT,
          "D7h3: an entry over the ready N row: rows 99 and 11 ready at once, the N frame continues before the page "
          "(holds %u)", (unsigned)pdos_pedia_diag()->holds);
    spout(OBS_P_ShowCivilopediaEntry, RA_PROD_HELP);
    CHECK(pdos_scene_depth() == 1 && !pdos_scene_is_ready(99) && !pdos_scene_is_ready(11) &&
              pdos_scene_is_ready(79) && pdos_compose_kind() == PDOS_FRAME_N,
          "D7h3: its end: rows 99 and 11 back, row 79 ready, the N frame");
    pdos_scene_set_ready(79, 0);
    spin(OBS_P_ShowCivilopediaEntry, RA_PROD_HELP);
    CHECK(!pdos_scene_is_ready(99) && pdos_compose_kind() == PDOS_FRAME_A && pdos_pedia_diag()->holds == 1u &&
              strstr(pdos_pedia_diag_line(), " covers 0 holds 1") != NULL,
          "D7h3: over the N row not ready: no hold (%s)", pdos_pedia_diag_line());
    spout(OBS_P_ShowCivilopediaEntry, RA_PROD_HELP);
    s = pdos_mkprobe(OBS_P_ShowCivilopediaSection, OBS_EXIT, RA_ANY, g_t += 100u);
    pdos_scene_on_probe(&s);
    CHECK(pdos_scene_depth() == 0, "D7h3: the stack empty again");
}

/* ---- OPT-GFX-EGA-05: the page with the program's driver EGA ------------------------------------------------ */
/* the pixels of a picture rectangle at (dx, dy) on page 0 that differ from the picture's E0 pixels (index 77: E0
 * gives 0 for x + y even, 14 for odd); transparent: an EGA 0 shows bg instead */
static int ega_diff(int16_t sx, int16_t sy, int w, int h, int dx, int dy, int transparent, uint8_t bg)
{
    int x, y, n = 0;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            uint8_t v = pdos_ega_pic_px(&g_pic, 77u, sx + x, sy + y);
            if (transparent && v == 0u) {
                v = bg;
            }
            n += px0(dx + x, dy + y) != v;
        }
    }
    return n;
}

static void test_ega(void)
{
    PdosMach *m;
    PdosDac dac;
    PdosPediaCell c;
    int16_t sx = 0, sy = 0;
    int all = 1, x, y, n0, n14;
    build_data();
    g_pic.has_e0 = 1u;
    g_pic.e0_first = 0u;
    g_pic.e0_last = 255u;
    g_pic.e0_n = 256u;
    g_pic.e0[77] = 0x0Eu;
    setup();
    pdos_ega_select(1);                              /* pdos_compose_reset gives VGA again (pdos_mach_reset) */
    m = pdos_mn();
    dac = m->dac;
    w16(ARGS, 3u);
    pin(OBS_P_ShowCivilopediaSection, RA_ANY);
    ev_dlg(DLG_LIST, 130u);
    ev_destroy(DLG_LIST);
    entry_args(3, 3);                                /* the Tank: an ICONPGA cell, G#20 (opaque) */
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    CHECK(pdos_pedia_cell_rect(2, pdos_pedia_cell(g_cells, 28u, 3), &c) &&
              ega_diff(c.sx, c.sy, c.w, c.h, c.dx, c.dy, 0, 0u) == 0,
          "EGA: the Tank's cell as page 1 holds it, through the picture's E0 table, opaque (%d differ)",
          ega_diff(c.sx, c.sy, c.w, c.h, c.dx, c.dy, 0, 0u));
    CHECK(px0(150, 150) == 15u && memcmp(m->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA: the background 15 (O8:066D), no grey 253 and no ICONPGA.PAL (R:1DC4:0484): the DAC unchanged");
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    ev_dlg(DLG_LIST, 130u);
    entry_args(2, 2);                                /* the Wall: CITYPIX2, a G#2 cut drawn by G#32 */
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    n0 = n14 = 0;
    for (y = 0x11; y < 0x11 + 0x31; y++) {
        for (x = 0x25; x < 0x25 + 0x31; x++) {
            n0 += px0(x, y) == 0u;
            n14 += px0(x, y) == 14u;
        }
    }
    CHECK(pdos_pedia_impr_cell(2, &sx, &sy) && ega_diff(sx, sy, 0x31, 0x31, 0x25, 0x11, 1, 15u) == 0 && n0 == 0 &&
              n14 > 0,
          "EGA: the Wall's picture through its E0 table, EGA colour 0 transparent over the 15 (%d differ, %d of 0)",
          ega_diff(sx, sy, 0x31, 0x31, 0x25, 0x11, 1, 15u), n0);
    CHECK(memcmp(m->dac.v, dac.v, sizeof dac.v) == 0, "EGA: no HILL.PAL (O8:0930, R:1DC4:0484)");
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    ev_dlg(DLG_LIST, 130u);
    entry_args(4, 0);                                /* the Desert: no SP256.PAL (O8:0AF0) */
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    CHECK(px0(150, 150) == 15u && memcmp(m->dac.v, dac.v, sizeof dac.v) == 0,
          "EGA: the terrain page in 15 and the DAC unchanged (O8:0AF0)");
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    ev_dlg(DLG_LIST, 130u);
    pdos_ega_select(0);
    entry_args(3, 3);
    pin(OBS_P_ShowPediaEntry, RA_ANY);
    for (y = c.dy + 2; y < c.dy + 8; y++) {
        for (x = c.dx + 2; x < c.dx + 8; x++) {
            all &= px0(x, y) == 77u;
        }
    }
    CHECK(all && px0(150, 150) == 253u && m->dac.v[253][0] == 61u, "VGA again: the cell's 77 and the grey 253");
    pout(OBS_P_ShowPediaEntry, RA_ANY);
    memset(&g_pic, 0, sizeof g_pic);
    build_data();
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_rules();
    test_index();
    test_details();
    test_run();
    test_hold();
    test_ega();
    test_p98();                         /* OPT-GFX-PC98-05 */
    pdos_pedia_set_log(NULL, NULL);
    pdos_pedia_set_query(NULL);
    pdos_pedia_reset();
    pdos_scene_reset();
    pdos_compose_reset();
    return pdos_check_finish("test_pdos_pedia");
}
