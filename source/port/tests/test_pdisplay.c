/*
 * test_pdisplay.c - the display axes of present/pdisplay.h (OPT-DISPLAY-MODEL-01..03, docs/display-model-record.md):
 * the settings names, the choice read from play_style/window_presentation/native_game_menu and the old windowless,
 * the axes in effect for each build, and the transition: published at once, waiting while the capture is held,
 * replaced, dropped, refused, in the order prepare, publish, retire.
 *
 * Usage: test_pdisplay <gamedata> <outdir>   (the arguments are not used)
 */
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "../present/pdisplay.h"
#include "pdos_check.h"

static char g_log[256];
static int g_refuse;

static void note(char c, const PDisplayAxes *from, const PDisplayAxes *to)
{
    size_t n = strlen(g_log);
    if (n + 4 < sizeof g_log) {
        g_log[n] = c;
        g_log[n + 1] = (char)('0' + from->style);
        g_log[n + 2] = (char)('0' + to->style);
        g_log[n + 3] = '\0';
    }
}

static int prepare(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to)
{
    (void)ctx;
    note('p', from, to);
    return g_refuse ? -1 : 0;
}

static void publish(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to)
{
    (void)ctx;
    note('P', from, to);
}

static void retire(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to)
{
    (void)ctx;
    note('r', from, to);
}

static PDisplayAxes axes(int style, int subtype, int menu)
{
    PDisplayAxes a;
    a.style = style;
    a.subtype = subtype;
    a.menu = menu;
    return a;
}

int main(int argc, char **argv)
{
    static const PDisplayOps ops = {prepare, publish, retire, NULL};
    const unsigned all = PDISPLAY_CAN_WINDOWLESS | PDISPLAY_CAN_SYSTEM75 | PDISPLAY_CAN_NATIVE | PDISPLAY_CAN_MENU;
    PDisplayAxes a;
    PDisplayAxes e;
    PDisplayAxes want;
    PDisplayState s;
    int bad;
    int why;
    (void)argc;
    (void)argv;

    /* the settings names, both ways */
    CHECK(wcscmp(pdisplay_style_key(PDISPLAY_WINDOWED), L"windowed") == 0 &&
              wcscmp(pdisplay_style_key(PDISPLAY_WINDOWLESS), L"windowless") == 0 &&
              pdisplay_style_key(-1) == NULL && pdisplay_style_key(PDISPLAY_STYLES) == NULL,
          "the play_style values");
    CHECK(wcscmp(pdisplay_subtype_key(PDISPLAY_WIN31), L"win31") == 0 &&
              wcscmp(pdisplay_subtype_key(PDISPLAY_SYSTEM75), L"system75") == 0 &&
              wcscmp(pdisplay_subtype_key(PDISPLAY_NATIVE), L"native") == 0 && pdisplay_subtype_key(3) == NULL,
          "the window_presentation values");
    CHECK(pdisplay_style_of(L"windowless") == PDISPLAY_WINDOWLESS &&
              pdisplay_style_of(L"windowed") == PDISPLAY_WINDOWED && pdisplay_style_of(L"Windowless") == -1 &&
              pdisplay_style_of(L"") == -1 && pdisplay_style_of(NULL) == -1,
          "play_style back: exact, lower case");
    CHECK(pdisplay_subtype_of(L"native") == PDISPLAY_NATIVE && pdisplay_subtype_of(L"win3") == -1 &&
              pdisplay_subtype_of(NULL) == -1,
          "window_presentation back");

    /* the choice from the settings */
    bad = pdisplay_intent(NULL, NULL, NULL, NULL, &a);
    CHECK(bad == 0 && a.style == PDISPLAY_WINDOWED && a.subtype == PDISPLAY_WIN31 && a.menu == 0,
          "an empty file: Windowed, Windows 3.1, no native menu");
    bad = pdisplay_intent(NULL, L"1", NULL, NULL, &a);
    CHECK(bad == 0 && a.style == PDISPLAY_WINDOWLESS, "no play_style: the old windowless \"1\" is Windowless");
    bad = pdisplay_intent(NULL, L"0", NULL, NULL, &a);
    CHECK(bad == 0 && a.style == PDISPLAY_WINDOWED, "the old windowless \"0\": Windowed");
    bad = pdisplay_intent(NULL, L"yes", NULL, NULL, &a);
    CHECK(bad == 0 && a.style == PDISPLAY_WINDOWED, "the old key's other values read as absent, as before: Windowed");
    bad = pdisplay_intent(L"windowed", L"1", NULL, NULL, &a);
    CHECK(bad == 0 && a.style == PDISPLAY_WINDOWED, "play_style wins over the old key");
    bad = pdisplay_intent(L"windowless", L"0", L"system75", L"1", &a);
    CHECK(bad == 0 && a.style == PDISPLAY_WINDOWLESS && a.subtype == PDISPLAY_SYSTEM75 && a.menu == 1,
          "each key read by itself");
    bad = pdisplay_intent(L"fullscreen", L"1", NULL, NULL, &a);
    CHECK(bad == PDISPLAY_BAD_STYLE && a.style == PDISPLAY_WINDOWLESS,
          "an unknown play_style is reported and reads as absent: the old key decides");
    bad = pdisplay_intent(NULL, NULL, L"system8", L"2", &a);
    CHECK(bad == (PDISPLAY_BAD_SUBTYPE | PDISPLAY_BAD_MENU) && a.subtype == PDISPLAY_WIN31 && a.menu == 0,
          "an unknown subtype and menu value: reported, Windows 3.1 and off");
    bad = pdisplay_intent(NULL, NULL, NULL, L"0", &a);
    CHECK(bad == 0 && a.menu == 0, "native_game_menu \"0\": off, understood");

    /* the axes in effect */
    a = axes(PDISPLAY_WINDOWLESS, PDISPLAY_SYSTEM75, 1);
    why = pdisplay_effective(&a, 0u, &e);
    CHECK(why == (PDISPLAY_WHY_STYLE | PDISPLAY_WHY_SUBTYPE | PDISPLAY_WHY_MENU) && e.style == PDISPLAY_WINDOWED &&
              e.subtype == PDISPLAY_WIN31 && e.menu == 0,
          "a build without the observer or adapters: Windowed, Windows 3.1, no native menu, every reason");
    why = pdisplay_effective(&a, PDISPLAY_CAN_WINDOWLESS, &e);
    CHECK(why == (PDISPLAY_WHY_SUBTYPE | PDISPLAY_WHY_MENU) && e.style == PDISPLAY_WINDOWLESS &&
              e.subtype == PDISPLAY_WIN31,
          "today's build: windowless play shows; System 7 falls back to Windows 3.1");
    why = pdisplay_effective(&a, all, &e);
    CHECK(why == 0 && pdisplay_equal(&a, &e), "every adapter: the intent itself");
    a = axes(PDISPLAY_WINDOWED, PDISPLAY_NATIVE, 0);
    why = pdisplay_effective(&a, PDISPLAY_CAN_WINDOWLESS | PDISPLAY_CAN_MENU, &e);
    CHECK(why == PDISPLAY_WHY_SUBTYPE && e.subtype == PDISPLAY_WIN31 && e.menu == 0,
          "native windows without their adapter fall back; the menu stays off as chosen");
    a = axes(PDISPLAY_WINDOWED, PDISPLAY_WIN31, 1);
    why = pdisplay_effective(&a, PDISPLAY_CAN_MENU, &e);
    CHECK(why == 0 && e.menu == 1, "the native menu needs no native windows");
    a = axes(7, 9, 2);
    why = pdisplay_effective(&a, all, &e);
    CHECK(why == (PDISPLAY_WHY_STYLE | PDISPLAY_WHY_SUBTYPE) && e.style == PDISPLAY_WINDOWED &&
              e.subtype == PDISPLAY_WIN31 && e.menu == 1,
          "values out of range fall back");

    /* the transition: published at once */
    a = axes(PDISPLAY_WINDOWED, PDISPLAY_WIN31, 0);
    pdisplay_init(&s, &a, PDISPLAY_CAN_WINDOWLESS);
    CHECK(pdisplay_equal(&s.intent, &a) && pdisplay_equal(&s.effective, &a) && !s.has_pending, "the start");
    g_log[0] = '\0';
    want = axes(PDISPLAY_WINDOWLESS, PDISPLAY_WIN31, 0);
    CHECK(pdisplay_request(&s, &want, 0u, &ops) == PDISPLAY_APPLIED && s.effective.style == PDISPLAY_WINDOWLESS &&
              s.intent.style == PDISPLAY_WINDOWLESS && strcmp(g_log, "p01P01r01") == 0,
          "Windowless: prepared, published, the old retired (%s)", g_log);
    g_log[0] = '\0';
    CHECK(pdisplay_request(&s, &want, 0u, &ops) == PDISPLAY_UNCHANGED && g_log[0] == '\0', "the same again: nothing");

    /* the subtype is remembered across windowless play */
    want = axes(PDISPLAY_WINDOWLESS, PDISPLAY_SYSTEM75, 0);
    CHECK(pdisplay_request(&s, &want, 0u, &ops) == PDISPLAY_UNCHANGED && s.intent.subtype == PDISPLAY_SYSTEM75 &&
              s.effective.subtype == PDISPLAY_WIN31 && g_log[0] == '\0',
          "an unavailable subtype is kept as the intent; nothing shown changes");
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_SYSTEM75, 0);
    CHECK(pdisplay_request(&s, &want, 0u, &ops) == PDISPLAY_APPLIED && s.effective.style == PDISPLAY_WINDOWED &&
              s.effective.subtype == PDISPLAY_WIN31 && s.intent.subtype == PDISPLAY_SYSTEM75,
          "back to Windowed: the remembered subtype asked for, Windows 3.1 in effect");

    /* waiting while the capture is held */
    g_log[0] = '\0';
    want = axes(PDISPLAY_WINDOWLESS, PDISPLAY_SYSTEM75, 0);
    CHECK(pdisplay_request(&s, &want, PDISPLAY_BUSY_CAPTURE, &ops) == PDISPLAY_DEFERRED && s.has_pending &&
              s.effective.style == PDISPLAY_WINDOWED && s.intent.style == PDISPLAY_WINDOWLESS && g_log[0] == '\0',
          "a drag or menu holds the mouse: the choice is kept, nothing prepared or shown");
    CHECK(pdisplay_boundary(&s, PDISPLAY_BUSY_CAPTURE, &ops) == PDISPLAY_DEFERRED && s.has_pending && g_log[0] == '\0',
          "still held: still waiting");
    CHECK(pdisplay_boundary(&s, 0u, &ops) == PDISPLAY_APPLIED && !s.has_pending &&
              s.effective.style == PDISPLAY_WINDOWLESS && strcmp(g_log, "p01P01r01") == 0,
          "released: published at the boundary, once (%s)", g_log);
    g_log[0] = '\0';
    CHECK(pdisplay_boundary(&s, 0u, &ops) == PDISPLAY_UNCHANGED && g_log[0] == '\0', "nothing waits any more");

    /* a waiting request replaced, then dropped */
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_SYSTEM75, 0);
    CHECK(pdisplay_request(&s, &want, PDISPLAY_BUSY_CAPTURE, &ops) == PDISPLAY_DEFERRED, "Windowed waits");
    want = axes(PDISPLAY_WINDOWLESS, PDISPLAY_SYSTEM75, 0);
    CHECK(pdisplay_request(&s, &want, PDISPLAY_BUSY_CAPTURE, &ops) == PDISPLAY_UNCHANGED && !s.has_pending &&
              s.intent.style == PDISPLAY_WINDOWLESS && g_log[0] == '\0',
          "back to the style in effect before the boundary: the waiting change is dropped");
    CHECK(pdisplay_boundary(&s, 0u, &ops) == PDISPLAY_UNCHANGED && g_log[0] == '\0', "and never shown");

    /* refusals: the presentation and the intent of before stay */
    g_refuse = 1;
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_SYSTEM75, 0);
    CHECK(pdisplay_request(&s, &want, 0u, &ops) == PDISPLAY_REFUSED && s.effective.style == PDISPLAY_WINDOWLESS &&
              s.intent.style == PDISPLAY_WINDOWLESS && strcmp(g_log, "p10") == 0,
          "a refused preparation: nothing published, the intent as before (%s)", g_log);
    g_log[0] = '\0';
    CHECK(pdisplay_request(&s, &want, PDISPLAY_BUSY_CAPTURE, &ops) == PDISPLAY_DEFERRED, "waits again");
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_WIN31, 0);
    CHECK(pdisplay_request(&s, &want, PDISPLAY_BUSY_CAPTURE, &ops) == PDISPLAY_DEFERRED &&
              s.pending.subtype == PDISPLAY_WIN31 && s.prior.style == PDISPLAY_WINDOWLESS &&
              s.prior.subtype == PDISPLAY_SYSTEM75,
          "a newer request replaces the waiting one; the intent of before the first is kept");
    CHECK(pdisplay_boundary(&s, 0u, &ops) == PDISPLAY_REFUSED && !s.has_pending &&
              s.effective.style == PDISPLAY_WINDOWLESS && s.intent.style == PDISPLAY_WINDOWLESS &&
              s.intent.subtype == PDISPLAY_SYSTEM75 && strcmp(g_log, "p10") == 0,
          "refused at the boundary: the intent of before the first waiting request (%s)", g_log);
    g_refuse = 0;

    /* no adapter for the native menu: its choice is kept, nothing shown changes */
    g_log[0] = '\0';
    want = s.intent;
    want.menu = 1;
    CHECK(pdisplay_request(&s, &want, 0u, &ops) == PDISPLAY_UNCHANGED && s.intent.menu == 1 && s.effective.menu == 0 &&
              g_log[0] == '\0',
          "the native menu without its adapter: remembered, not shown");
    /* no callbacks at all */
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_WIN31, 0);
    CHECK(pdisplay_request(&s, &want, 0u, NULL) == PDISPLAY_APPLIED && s.effective.style == PDISPLAY_WINDOWED,
          "without callbacks the axes in effect still follow");
    /* OPT-DISPLAY-NATIVE-WINDOWS-02: a capability lost during the run (pdisplay_withdraw) */
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_NATIVE, 1);
    pdisplay_init(&s, &want, all);
    g_log[0] = '\0';
    why = pdisplay_withdraw(&s, PDISPLAY_CAN_NATIVE, &ops);
    CHECK(why == PDISPLAY_WHY_SUBTYPE && s.effective.subtype == PDISPLAY_WIN31 && s.effective.menu == 1 &&
              s.intent.subtype == PDISPLAY_NATIVE && (s.caps & PDISPLAY_CAN_NATIVE) == 0u && strcmp(g_log, "P00r00") == 0,
          "withdraw: native falls back to Windows 3.1 at once, published then retired without a prepare, the intent kept "
          "(%d, %s)", why, g_log);
    g_log[0] = '\0';
    why = pdisplay_withdraw(&s, PDISPLAY_CAN_NATIVE, &ops);
    CHECK(why == 0 && g_log[0] == '\0' && s.effective.subtype == PDISPLAY_WIN31, "withdraw again: nothing changes");
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_NATIVE, 1);
    CHECK(pdisplay_request(&s, &want, 0u, &ops) == PDISPLAY_UNCHANGED && s.effective.subtype == PDISPLAY_WIN31,
          "withdraw: a later request for native stays on Windows 3.1");
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_WIN31, 0);
    pdisplay_init(&s, &want, all);
    g_log[0] = '\0';
    CHECK(pdisplay_withdraw(&s, PDISPLAY_CAN_NATIVE, &ops) == 0 && g_log[0] == '\0' &&
              s.effective.subtype == PDISPLAY_WIN31,
          "withdraw while Windows 3.1 is in effect: nothing published");
    /* a waiting change to native, the capability lost before the boundary: the change is dropped */
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_WIN31, 0);
    pdisplay_init(&s, &want, all);
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_NATIVE, 0);
    CHECK(pdisplay_request(&s, &want, PDISPLAY_BUSY_CAPTURE, &ops) == PDISPLAY_DEFERRED && s.has_pending,
          "native waits for the release");
    g_log[0] = '\0';
    CHECK(pdisplay_withdraw(&s, PDISPLAY_CAN_NATIVE, &ops) == 0 && !s.has_pending && g_log[0] == '\0' &&
              pdisplay_boundary(&s, 0u, &ops) == PDISPLAY_UNCHANGED && s.effective.subtype == PDISPLAY_WIN31 &&
              s.intent.subtype == PDISPLAY_NATIVE,
          "withdraw with native waiting: the waiting change is dropped, the intent kept");
    /* a waiting change of the style survives the loss of native */
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_NATIVE, 0);
    pdisplay_init(&s, &want, all);
    want = axes(PDISPLAY_WINDOWLESS, PDISPLAY_NATIVE, 0);
    (void)pdisplay_request(&s, &want, PDISPLAY_BUSY_CAPTURE, &ops);
    g_log[0] = '\0';
    why = pdisplay_withdraw(&s, PDISPLAY_CAN_NATIVE, &ops);
    CHECK(why == PDISPLAY_WHY_SUBTYPE && s.has_pending && s.pending.style == PDISPLAY_WINDOWLESS &&
              s.pending.subtype == PDISPLAY_WIN31 && s.effective.subtype == PDISPLAY_WIN31,
          "withdraw with Windowless waiting: Windows 3.1 now, Windowless still waits (%d)", why);
    CHECK(pdisplay_boundary(&s, 0u, &ops) == PDISPLAY_APPLIED && s.effective.style == PDISPLAY_WINDOWLESS &&
              s.effective.subtype == PDISPLAY_WIN31,
          "and Windowless at the boundary, with Windows 3.1 remembered in effect");
    /* OPT-DISPLAY-NATIVE-WINDOWS-06: the capability given back (a retry): nothing changes until the next request, which
       publishes the intent's native subtype through the full transition (prepared) */
    want = axes(PDISPLAY_WINDOWED, PDISPLAY_NATIVE, 0);
    pdisplay_init(&s, &want, all);
    (void)pdisplay_withdraw(&s, PDISPLAY_CAN_NATIVE, &ops);
    g_log[0] = '\0';
    CHECK(pdisplay_admit(&s, PDISPLAY_CAN_NATIVE) == s.caps && (s.caps & PDISPLAY_CAN_NATIVE) != 0u &&
              s.effective.subtype == PDISPLAY_WIN31 && g_log[0] == '\0',
          "admit: the capability back, nothing published yet");
    CHECK(pdisplay_request(&s, &want, 0u, &ops) == PDISPLAY_APPLIED && s.effective.subtype == PDISPLAY_NATIVE &&
              strcmp(g_log, "p00P00r00") == 0,
          "admit, then the same intent requested again: native prepared, published, retired (%s)", g_log);

    return pdos_check_finish("test_pdisplay");
}
