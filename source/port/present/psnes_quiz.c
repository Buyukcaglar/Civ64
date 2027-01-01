/*
 * psnes_quiz.c - the SNES graphics' quiz: the observer bridge (psnes_quiz.h; docs/snes-graphics-record.md 34).
 *
 * The bridge follows AskCivilizationQuizQuestion (1178:0022) by its calls' returns, as pdos_scn_news.c does for the
 * DOS quiz: its dialog (GR_DialogOpen at 1178:003C, template 149) begins the page, the title and the pages
 * (DrawCenteredScreenText), the picture's advance (GR_PicRead), the texts (TextBoxSetup's g_messageText), each
 * answer's two advances (GetIndCString 82h) and the question and answers (MenuZ's text, psnes_dialog_menuz) fill it;
 * MenuZ's run shows the answers after the text, the waits after CORRECT and INCORRECT the core's last text; the
 * dialog's close (1178:07D1) ends it.  The page is psnes_pedia_page.c's psnes_quiz_draw.  Nothing of the core is
 * written: the choice is the core's MenuZ's (its keys, a click on an answer's control, its OK).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "pamiga_core.h"
#include "psnes_dialog.h"
#include "psnes_quiz.h"
#include "w16_obs.h"

#define RA_DIALOG 0x11780041u           /* GR_DialogOpen(95h, ...) */
#define RA_TITLE 0x1178010Bu            /* DrawCenteredScreenText(title, A0h, 8, 0) */
#define RA_PAGES 0x11780344u            /* DrawCenteredScreenText(pages, 3Ch, B8h, 0) */
#define RA_PICTURE 0x117801EDu          /* GR_PicRead(44Ch + the advance, ...) */
#define RA_QUESTION 0x117801C0u         /* TextBoxSetup(g_messageText): KING's QUIZ or QUIZ2 */
#define RA_CORRECT 0x1178065Fu          /* CORRECT */
#define RA_WRONG 0x11780736u            /* INCORRECT */
#define RA_FIRST 0x11780524u            /* GetIndCString(82h, an answer's first advance) */
#define RA_SECOND 0x11780554u           /* its second */
#define RA_MENU 0x117805C3u             /* MenuZ(port, g_messageText, ...) */
#define RA_WAIT_CORRECT 0x1178069Cu     /* WaitForKeyOrClick after CORRECT, */
#define RA_WAIT_WRONG 0x11780773u       /* after INCORRECT */
#define RA_CLOSE 0x117807D6u            /* GR_DialogClose */
#define PIC_ADVANCE0 0x44C
#define TEMPLATE 149u
#define ID_OK 101u
#define ID_OPTION 500u
#define TEXT_MAX 1024

static struct {
    int active, menu, waiting;
    int npairs, first_of_pair;
    uint16_t hwnd;
    uint32_t generation;
    PsnesQuizModel m;
} g;

void psnes_quiz_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
}

const PsnesQuizModel *psnes_quiz_model(void)
{
    return &g.m;
}

uint32_t psnes_quiz_generation(void)
{
    return g.generation;
}

#if CIV_OBSERVER
/* a core string folded to 20h..7Eh into out (cap bytes with the NUL), its line breaks and runs of blanks one blank */
static void core_text(uint32_t at, char *out, size_t cap)
{
    char raw[TEXT_MAX];
    size_t i, w = 0;
    uint32_t n = w16q_strn((vptr_t)at, raw, sizeof raw);
    if (n >= sizeof raw) n = 0u;
    for (i = 0; i < n; i++) {
        const char *r = raw[i] == '\r' || raw[i] == '\n' ? " " : pdos_fold_byte((uint8_t)raw[i]);
        size_t len = strlen(r);
        if (w + len + 1u > cap) break;
        if (r[0] == ' ' && len == 1u && (w == 0u || out[w - 1u] == ' ')) continue;
        memcpy(out + w, r, len);
        w += len;
    }
    while (w > 0u && out[w - 1u] == ' ') w--;
    out[w] = '\0';
}

/* text added to the page's lines in ink (after a blank line when lines are there) */
static void add(const char *text, int ink)
{
    int at = g.m.nlines, k;
    if (at > 0 && at < PSNES_PEDIA_LINES) {
        g.m.line[at][0] = '\0';
        g.m.ink[at++] = PSNES_QUIZ_DARK;
    }
    g.m.nlines = psnes_pedia_wrap(text, g.m.line, at, PSNES_PEDIA_LINES);
    for (k = at; k < g.m.nlines; k++) g.m.ink[k] = (uint8_t)ink;
}

/* the core's text in g_messageText as the page's text from its top */
static void staged(int ink)
{
    static char text[TEXT_MAX];
    core_text(PA_g_messageText, text, sizeof text);
    g.m.nlines = g.m.first = 0;
    g.m.stage = PSNES_QUIZ_TEXT;
    add(text, ink);
    g.generation++;
}

/* MenuZ's question after the text, its answers (with their advances when the core named one pair each) */
static void answers(const ObsProbe *p)
{
    static PsnesDialogModel dm;
    int k, known;
    if (!psnes_dialog_menuz(p, &dm)) return;
    for (k = 0; dm.title[k] != '\0'; k++)
        if (dm.title[k] == '\n') dm.title[k] = ' ';
    add(dm.title, PSNES_QUIZ_DARK);
    g.m.n = dm.n < PSNES_QUIZ_OPTIONS ? dm.n : PSNES_QUIZ_OPTIONS;
    known = g.npairs == dm.n;
    for (k = 0; k < g.m.n; k++) {
        const char *s = dm.option[k];
        while (*s == ' ') s++;
        strncpy(g.m.option[k], s, sizeof g.m.option[k] - 1u);
        g.m.option[k][sizeof g.m.option[k] - 1u] = '\0';
        if (!known) g.m.pair[k][0] = g.m.pair[k][1] = -1;
    }
}

static uint16_t control(uint16_t window, unsigned id)
{
    uint16_t h;
    int n = 0;
    for (h = w16q_wnd_first(window); h != 0u && n++ < 128; h = w16q_wnd_next(h)) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == id) return h;
    }
    return 0;
}

static int key(HostEvent *out, int max, unsigned vk, unsigned scan)
{
    if (max < 2) return 0;
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;
    out[0].vk = (uint16_t)vk;
    out[0].scan = (uint16_t)scan;
    out[0].ch = (uint16_t)(0x8000u | vk);
    out[1] = out[0];
    out[1].type = HOST_EV_KEYUP;
    out[1].ch = 0;
    return 2;
}

/* the core's choice read; the answers scrolled to it when it changed */
static void choice(void)
{
    int ok = 1, sel = core_word(PA_g_menuSelection, &ok);
    if (!ok || sel == g.m.sel) return;
    g.m.sel = sel;
    if (sel >= 0 && sel < g.m.top) g.m.top = sel;
    if (sel >= g.m.top + PSNES_PEDIA_ROWS) g.m.top = sel - PSNES_PEDIA_ROWS + 1;
    psnes_quiz_clamp(&g.m);
    g.generation++;
}
#endif

void psnes_quiz_event(const ObsEvent *e)
{
#if CIV_OBSERVER
    if (e->type == OBS_DLG_CREATE && g.active && g.hwnd == 0u && e->u.create.tmpl == TEMPLATE) g.hwnd = e->hwnd;
    if (e->type == OBS_WND_DESTROY && e->hwnd != 0u && e->hwnd == g.hwnd) {
        g.active = g.menu = g.waiting = g.m.shown = 0;
        g.hwnd = 0u;
        g.generation++;
    }
#else
    (void)e;
#endif
}

void psnes_quiz_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->id == OBS_P_GR_DialogOpen && p->phase == OBS_ENTER && p->ra == RA_DIALOG) {
        memset(&g.m, 0, sizeof g.m);
        g.m.advance = -1;
        g.m.sel = -1;
        g.m.shown = 1;
        g.active = 1;
        g.menu = g.waiting = g.npairs = 0;
        g.hwnd = 0u;
        g.generation++;
        return;
    }
    if (p->id == OBS_P_AskCivilizationQuizQuestion && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_AskCivilizationQuizQuestion);
        g.active = g.menu = g.waiting = g.m.shown = 0;
        g.hwnd = 0u;
        g.generation++;
        return;
    }
    if (!g.active) return;
    if (p->phase == OBS_ENTER) {
        switch (p->id) {
        case OBS_P_DrawCenteredScreenText:
            if (p->ra == RA_TITLE) core_text(w16q_arg32(p, 0), g.m.title, sizeof g.m.title);
            else if (p->ra == RA_PAGES) core_text(w16q_arg32(p, 0), g.m.pages, sizeof g.m.pages);
            g.generation++;
            break;
        case OBS_P_GR_PicRead:
            if (p->ra == RA_PICTURE) g.m.advance = (int16_t)w16q_arg16(p, 0) - PIC_ADVANCE0;
            g.generation++;
            break;
        case OBS_P_TextBoxSetup:
            if (p->ra == RA_QUESTION) staged(PSNES_QUIZ_RED);
            else if (p->ra == RA_CORRECT) staged(PSNES_QUIZ_BLUE);
            else if (p->ra == RA_WRONG) staged(PSNES_QUIZ_RED);
            break;
        case OBS_P_GetIndCString:
            if (p->ra == RA_FIRST) g.first_of_pair = (int16_t)w16q_arg16(p, 1);
            if (p->ra == RA_SECOND && g.npairs < PSNES_QUIZ_OPTIONS) {
                g.m.pair[g.npairs][0] = (int8_t)g.first_of_pair;
                g.m.pair[g.npairs][1] = (int8_t)(int16_t)w16q_arg16(p, 1);
                g.npairs++;
            }
            break;
        case OBS_P_MenuZ:
            if (p->ra != RA_MENU) break;
            answers(p);
            g.menu = 1;
            g.m.stage = PSNES_QUIZ_TEXT;
            g.m.first = g.m.top = 0;
            g.m.sel = -1;
            choice();
            g.generation++;
            break;
        case OBS_P_WaitForKeyOrClick:
            if (p->ra == RA_WAIT_CORRECT || p->ra == RA_WAIT_WRONG) g.waiting = 1;
            break;
        case OBS_P_GR_DialogClose:
            if (p->ra == RA_CLOSE) {
                g.m.shown = 0;
                g.generation++;
            }
            break;
        default: break;
        }
        return;
    }
    if (p->id == OBS_P_MenuZ && p->ra == RA_MENU) {
        OBS_AT_EXIT(OBS_P_MenuZ);
        g.menu = 0;
        g.m.n = 0;
        g.m.stage = PSNES_QUIZ_TEXT;
        g.generation++;
    } else if (p->id == OBS_P_WaitForKeyOrClick && (p->ra == RA_WAIT_CORRECT || p->ra == RA_WAIT_WRONG)) {
        OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);
        g.waiting = 0;
    }
#else
    (void)p;
#endif
}

int psnes_quiz_ready(void)
{
#if CIV_OBSERVER
    W16qWnd w;
    if (!g.active || !g.m.shown || g.hwnd == 0u || w16q_active() != g.hwnd || !w16q_wnd(g.hwnd, &w) || !w.shown)
        return 0;
    if (g.menu) choice();
    return 1;
#else
    return 0;
#endif
}

int psnes_quiz_paging(void)
{
#if CIV_OBSERVER
    return g.m.shown && g.m.stage == PSNES_QUIZ_TEXT && (g.menu || g.m.first + PSNES_PEDIA_ROWS < g.m.nlines);
#else
    return 0;
#endif
}

#if CIV_OBSERVER
static void lines(int by)
{
    g.m.first += by;
    psnes_quiz_clamp(&g.m);
    g.generation++;
}

/* the next six lines or, after the last, the answers */
static void next(void)
{
    if (g.m.first + PSNES_PEDIA_ROWS < g.m.nlines) {
        lines(PSNES_PEDIA_ROWS);
        return;
    }
    if (!g.menu) return;
    g.m.stage = PSNES_QUIZ_ANSWERS;
    g.generation++;
}
#endif

void psnes_quiz_key(unsigned vk)
{
#if CIV_OBSERVER
    if (!psnes_quiz_paging()) return;
    if (vk == 0x26u) lines(-1);                                 /* Up, Down */
    else if (vk == 0x28u) lines(1);
    else if (vk == 0x21u) lines(-PSNES_PEDIA_ROWS);             /* Page Up, Page Down */
    else if (vk == 0x22u) lines(PSNES_PEDIA_ROWS);
    else next();
#else
    (void)vk;
#endif
}

int psnes_quiz_filter(const HostEvent *e, HostEvent *out, int max)
{
#if CIV_OBSERVER
    int arg = -1;
    uint16_t h;
    if (!psnes_quiz_ready()) return 0;
    if (e->type == HOST_EV_RBUTTONDOWN) {       /* the edition's B: the text's next lines */
        if (psnes_quiz_paging()) next();
        return 0;
    }
    if (e->type != HOST_EV_LBUTTONDOWN) return 0;
    switch (psnes_quiz_hit(&g.m, e->x, e->y, &arg)) {
    case PSNES_PEDIA_HIT_UP:
        if (g.m.stage == PSNES_QUIZ_ANSWERS) g.m.top--;
        else g.m.first--;
        psnes_quiz_clamp(&g.m);
        g.generation++;
        return 0;
    case PSNES_PEDIA_HIT_DOWN:
        if (g.m.stage == PSNES_QUIZ_ANSWERS) g.m.top++;
        else g.m.first++;
        psnes_quiz_clamp(&g.m);
        g.generation++;
        return 0;
    case PSNES_PEDIA_HIT_LINE:
        if (!g.menu) return 0;
        h = control(g.hwnd, arg == g.m.sel ? ID_OK : ID_OPTION + (unsigned)arg);
        if (h != 0u) return core_click(h, out, max);
        return arg == g.m.sel ? key(out, max, 0x0Du, 0x1Cu) : 0;
    case PSNES_PEDIA_HIT_PAGE:
        if (psnes_quiz_paging()) {
            next();
            return 0;
        }
        return g.waiting ? key(out, max, 0x0Du, 0x1Cu) : 0;
    default: return 0;
    }
#else
    (void)e;
    (void)out;
    (void)max;
    return 0;
#endif
}
