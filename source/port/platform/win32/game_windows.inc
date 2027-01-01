/*
 * game_windows.inc - OPT-DISPLAY-NATIVE-WINDOWS-02/03 (docs/native-windows-record.md): the OS native windows' host
 * bridge, included into host_win32.c (its window, picture and transition statics).
 *
 * While the windowed subtype in effect is OS native windows and pnwin_admit admits the scene (the Windows graphics
 * showing the core's frame, windowed), every Win16 top-level window has a host window of its own (class
 * Civ64GameWindow, owned by the civ64 window, which stays the stage: the Win16 desktop), and every open popup of
 * w16's menu loop a frameless float. The Win16 model owns identity, text, geometry, order and lifetime; this bridge
 * follows it at every show of the picture (gw_sync from host_show, the snapshot read inside the observer's guard) and
 * owns only its host windows:
 *  - identity: a slot per host window, keyed by the Win16 handle and w16's creation serial (pnwin_plan): stale
 *    identities are destroyed before new host windows are made, so a recycled handle never reaches an old window;
 *  - lifetime: made hidden, placed, then shown without activation; hidden while the Win16 window is hidden or
 *    minimized (its icon stays on the stage) or outside the picture; destroyed after the Win16 window; all retired
 *    when the scene is not admitted, the subtype changes or the civ64 window goes;
 *  - geometry: the client shows the body (the Win16 window less its frame and caption) at the stage's view pixels,
 *    pnwin_view_rect of the current layout, at the same screen place as on the stage; the native frame around it at
 *    the host window's own DPI (AdjustWindowRectExForDpi); z-order as w16's, floats on top, just above the stage;
 *  - pixels: the stage's picture (present/ drew it: the profile, scaling, 1:1, CRT, the map layer) copied 1:1 where it
 *    changed (gw_damage from host_show) and at WM_PAINT, each pixel once (NW-08, gw_paint); the band of a Win16 window
 *    around its body (its frame and caption, which the native frame does not cover pixel for pixel: the transparent
 *    sizing border shows what is under it) shows the picture's line just outside it, on the stage and on the host
 *    clients below that window, never black (NW-07 drew black there: the user's flicker and "thin shadow");
 *  - failure: a host window that cannot be made rolls this sync back (the candidates made in it are destroyed, the
 *    slots before it stay), and the subtype falls back to Simulated Windows 3.1 at the next boundary
 *    (pdisplay_withdraw, PDISPLAY_WHY_SUBTYPE) with the reason kept (hw_native_windows_failure); the run goes on.
 * Input (OPT-DISPLAY-NATIVE-WINDOWS-04): a host client's mouse goes into the stage's own mouse path (mouse(), the
 * arrival stage) at the view pixel its client point shows (pnwin_point's input: the slot's view rectangle plus the
 * client point), so the game gets the same frame point and the same events as from the stage; the capture the
 * arrival stage takes is the host window's (one mouse owner); the keyboard stays the stage's (one keyboard owner: the
 * host windows are never activated; a press on one brings the civ64 window to the front); the cursor is the stage's
 * (the game's cursor, the torch over a menu area).
 * The native frame (OPT-DISPLAY-NATIVE-WINDOWS-05) stands for the Win16 window's own frame: a press on its caption,
 * system-menu icon, minimize / maximize button or sizing border is delivered as a press on the same part of the Win16
 * window (pnwin_read's visible point of that part, PNWinEntry.ax/ay), and the drag that follows moves the pointer by
 * the same number of view pixels from there, so w16's own move/size loop (outline, WM_GETMINMAXINFO, MoveWindow),
 * box tracking, system menu and modal rules run as in Simulated Windows 3.1. A part with no visible point (covered by
 * another Win16 window) is refused (a beep; counted). The close button: the game's main window (the one with the
 * menu) the civ64 window's close path; another window with a system menu a double click on its Win16 system-menu box
 * (Windows 3.1's close). No native move/size loop ever runs, so the game never pauses for one.
 * The map window (NW-08, docs/native-windows-record.md 14): the stage is the game's CIVILIZATION window (pnwin_main),
 * not the Win16 desktop: w16 fills the screen with that window's client (w16_native_map_want; its Win16 frame, caption
 * and scroll bars outside the screen), it gets no host window, its menu is the stage's native menu, and its own Win16
 * scroll bars are the stage's native ones (gw_bars_sync gives their range, page and position; a press on one is
 * followed here without Windows' modal scroll loop and posted to the window as its own bar sends it: user_scrolltrack.c,
 * w16_native_scroll). The windows below it are behind it (not shown).
 * Developer switch: the environment variable CIV64_NATIVE_WINDOWS=1 makes the subtype this run's choice (never saved);
 * the Options row is the player's way (OPT-DISPLAY-NATIVE-WINDOWS-06).
 */

#define GW_CLASS L"Civ64GameWindow"
#define GW_COV_MAX 32                  /* covered parts kept per host window; more: none drawn black */

typedef struct GwSlot {
    PNWinKey key;                      /* used, kind, chrome, Win16 handle and serial */
    HWND hwnd;
    DWORD style, exstyle;
    PresentRect v;                     /* the view rectangle its client shows (empty: hidden) */
    PresentRect cover;                 /* the stage's part under the Win16 window (windows only) */
    int ncov;                          /* its covered parts, client coordinates */
    RECT cov[GW_COV_MAX];              /* (counted; NW-08: no longer drawn black, gw_paint) */
    int shown;                         /* shown now */
    int active;                        /* its caption drawn active */
    int has_menu;
    RECT placed;                       /* the outer rectangle last given (screen) */
    char text[128];                    /* the Win16 text last given */
    uint16_t parts;                    /* OPT-DISPLAY-NATIVE-WINDOWS-05: the Win16 frame parts with a visible point */
    int16_t ax[PNWIN_PARTS], ay[PNWIN_PARTS];
    int menu;                          /* NW-14: the native game menu is attached to it (its bar above the client) */
    RECT fix;                          /* NW-14: the outer rectangle's correction for the bar as Windows lays it out */
    int z;                             /* NW-08: its entry's place in the snapshot (0 the topmost) */
    /* NW-09: the centred title: the caption's own text and icon hidden (SetWindowThemeAttribute) and the text drawn by a
     * click-through layered window over the caption (gw_title), owned by the host window */
    HWND title;
    int text_hidden;
    RECT tdrawn;                       /* the title's rectangle last drawn (screen), its state then */
    int tactive;
    int tmode;
    UINT tdpi;
    int32_t text_w;
    COLORREF tcolor;
    int topacity;
    /* NW-09b: the compact title strip (gw_compact; docs/native-windows-record.md 15): no Windows caption but a sizing
     * frame (WS_THICKFRAME: Windows 11's border, rounded corners and shadow) whose top non-client part is a strip of
     * gw_cap_px pixels drawn here (gw_strip_paint): the title centred, a close button */
    int compact;
    int sizable;                       /* the Win16 window is sizable (the sizing frame takes a press only then) */
    int sysbox;                        /* the Win16 window has a system menu: the strip's close button */
    int close_hot;                     /* the pointer over the close button (WM_NCMOUSEMOVE until it leaves it:
                                          gw_close_hover) */
    int close_down;                    /* the close button pressed: the capture held until the release */
    int close_in;                      /* ... and the pointer still over it */
    COLORREF sbg;                      /* the strip's background last drawn */
    int32_t cap;                       /* the strip's height last drawn (pixels) */
    /* NW-09c (the user's "make Status window width same as World Map one", 2026-11-03; docs/native-windows-record.md
     * 15): client pixels added beside the view rectangle (gw_link_widths): the Status window as wide as the World Map,
     * the panel centred: xl of them left of it, xw - xl right */
    int32_t xw;
    int32_t xl;
    /* NW-10 (docs/native-windows-record.md 16): a panel of the Amiga or Atari ST play page (PNWIN_KIND_PANEL): its
     * strip's look and the page's pens, its pixels (a DIB of the client's size that present_panel_render draws: the
     * panel is not on the stage's picture), its placement's measured left border */
    int look;
    uint32_t pens[PNWIN_PENS];
    HDC pdc;
    HBITMAP pbm;
    HGDIOBJ pold;
    uint32_t *pbits;
    int32_t pw, ph;
    int pdirty;
    LONG pborder;
    int pn;                            /* MODERN-56: the panel shown pn times larger (present_tool_panel_n), else 1 */
} GwSlot;

/* NW-10: a panel's place: its client's origin from the stage's client origin (screen pixels), set by the player's drag
 * (or civ64.cfg); unset, the World Map's visible frame stands at the stage's client corner and the status panel's
 * right below it. Docked: its right or bottom edge was dropped on the play area's, and follows it. Kept for the run
 * (every retirement, profile switch and admission change) and remembered in civ64.cfg (hw_native_windows_panels) */
typedef struct GwPanelPlace {
    int set;
    LONG x, y;
    int dock_r, dock_b;
} GwPanelPlace;
static GwPanelPlace g_gw_panel[2];
static int g_gw_panels;                /* NW-10: the snapshot in effect is the panels' (the Amiga or Atari ST page) */
static int g_gw_pfill;                 /* MODERN-49: the map window fills for the Amiga or Atari ST page (gw_admit_now) */
static int g_gw_pause;                 /* FORUM-63 (N2): the DOS or SNES graphics show a full screen of their own over the
                                          game in play (a city, the Civilopedia, a report): the host windows are hidden,
                                          the stage stays the map window (its fill, bars and menu) until it ends
                                          (gw_admit_now) */
/* NW-10: a panel's own drag (no Win16 window: the host moves it): the outline follows the pointer, the release places
 * the panel there; the magnetic edges as a Win16 window's (g_gw_drag's targets) */
typedef struct GwPanelDrag {
    int on;
    int slot;
    POINT down;
    PresentRect ext0;
    RECT now;
    int moves;
    int drops;
    int cancels;
} GwPanelDrag;
static GwPanelDrag g_gw_pdrag;
static uint32_t g_gw_pcache[PNWIN_PAGE_LEFT * 200];   /* NW-10: the page's column as last rendered */
static int g_gw_pcache_ok;
static uint32_t g_gw_prenders;         /* NW-10: the panels' renders (tests) */

/* NW-08 (docs/native-windows-record.md 14): the game's map window (pnwin_main), which the stage is: no host window of
 * its own; its native chrome, menu and scroll bars are the stage's, and w16 fills the screen with its client
 * (w16_native_map_want) */
typedef struct GwMain {
    int on;
    uint16_t h16;
    uint32_t serial;
} GwMain;

/* NW-08: the stage's native scroll bars, the map window's own (w16_native_scroll_info), as last given; and the press
 * on one that is being followed (no native scroll loop runs: the game goes on meanwhile) */
typedef struct GwBar {
    int on;                            /* the Win16 bar exists (else shown disabled) */
    int16_t min, max, pos, page;
} GwBar;
typedef struct GwTrack {
    int on;
    int vert;
    int part;                          /* PNWIN_SB_* of the press; PNWIN_SB_THUMBTRACK: the thumb dragged */
    int grab;                          /* the thumb: the pointer's distance from its start */
    int16_t pos;                       /* the thumb: the position last sent */
    int repeats;                       /* the repeat timer's steps */
} GwTrack;
/* NW-08: the stage's growth kept for a part it gained as the map window (its menu, its scroll bars) */
typedef struct GwKeep {
    int on;
    LONG dw, dh;
} GwKeep;
#define GW_BAR_TIMER 0x4E57u           /* the repeat of a press on an arrow or the track (user_scrolltrack.c's) */
#define GW_BAR_FIRST_MS 400u
#define GW_BAR_REPEAT_MS 100u

/* OPT-DISPLAY-NATIVE-WINDOWS-05: a press on a native frame part delivered as a press on the Win16 part: while the left
 * button stays down the pointer is the Win16 point moved by the screen pixels the real pointer moved */
typedef struct GwDrag {
    int on;
    POINT down;                        /* the real pointer at the press (screen) */
    int32_t vx, vy;                    /* the Win16 part's view pixel (stage client) */
    /* NW-09: the magnetic edges: the dragged window's visible frame at the press (screen), the edges the part moves,
     * the targets (the other shown host windows' visible frames, the stage's play area from inside, the stage's
     * visible frame from outside) and the threshold, all taken at the press */
    int edges;
    PresentRect ext0;
    int ntg;
    PNWinSnapTarget tg[PNWIN_MAX + 2];
    int32_t thr;
} GwDrag;
#define GW_SNAP_PX 10                  /* the magnetic edges' reach at 96 DPI */
#define GW_TITLE_CLASS L"Civ64GameTitle"
#define GW_CAP_PX 19                   /* NW-09b: the compact strip's height at 96 DPI (the Win16 caption's 19 rows) */
#define GW_CLOSE_PX 24                 /* NW-09b: its close button's width at 96 DPI */
#define GW_EDGE_PX 4                   /* NW-09b: the sizing edge at the strip's top at 96 DPI */
#define GW_OUTLINE_CLASS L"Civ64DragOutline"   /* NW-09e: the move/size outline of a frameless window (gw_track) */
static HWND g_gw_outline;              /* NW-09e: that outline's window (made at the first drag, owned by the stage) */
static RECT g_gw_outline_r;            /* where it shows (screen); empty: hidden */
static int g_gw_outline_class;
static uint32_t g_gw_outline_draws;    /* its pictures drawn (tests) */
static void gw_outline_hide(void);

static GwSlot g_gw[PNWIN_MAX];
static PNWinSnap g_gw_snap;            /* the last snapshot read (applied again when the stage moves or resizes) */
static int g_gw_have_snap;
static int g_gw_on;                    /* the subtype in effect is OS native windows */
static int g_gw_class;                 /* the window class is registered */
static int g_gw_dev = -1;              /* the developer switch: -1 not read yet, 0 off, 1 on */
static int g_gw_dev_set = -1;          /* tests: -1 the environment, else the switch */
static int g_gw_admit = -1;            /* the last admission (PNWIN_*), -1 none yet */
static int g_gw_failed;                /* a failure waits for the next boundary's fallback */
static int g_gw_withdrawn;             /* 06: the subtype fell back after a failure in this run (until a retry) */
static int g_gw_failure;               /* the last failure (HW_GW_FAIL_*), kept for the record and Options */
static int g_gw_fail_next;             /* tests: the n-th next creation fails (1: the next) */
static int g_gw_destroying;            /* the bridge destroys a host window itself */
static int g_gw_applying;              /* re-entry guard */
static GwDrag g_gw_drag;
static HWND g_gw_order[PNWIN_MAX];     /* the shown host windows' order last applied, the topmost first */
static int g_gw_norder;
static HwNativeWindowsStats g_gw_stats;
static GwMain g_gw_main;               /* NW-08 */
/* g_gw_bars (host_win32.c, NW-08): the stage shows the scroll bars */
static GwBar g_gw_bar[2];              /* NW-08: SB_HORZ 0, SB_VERT 1 */
static GwTrack g_gw_track;
static int g_gw_track_ending;          /* NW-08: the bridge releases the stage's capture itself */
static GwKeep g_gw_keep_bars;          /* NW-08: the stage's growth for its scroll bars */
static GwKeep g_gw_keep_menu;          /* NW-08: and for the map window's menu */
static int g_gw_title_class;           /* NW-09: the title windows' class is registered */
static int g_gw_bars_theme = -1;       /* NW-09: the theme given to the stage's scroll bars (-1 none, 0 default, 1 dark) */
static int g_gw_chrome = -1;           /* NW-09: the title bars' mode given (0 light, 1 dark, 2 Modern's chrome) */
static HwNativeSnapStats g_gw_snapst;  /* NW-09 */

static void gw_place(GwSlot *s);
static LRESULT CALLBACK gw_wndproc(HWND h, UINT msg, WPARAM w, LPARAM l);
static void gw_title(GwSlot *s, int force);
static void gw_strip_paint(GwSlot *s);
static void gw_close_check(GwSlot *s);

/* the developer switch: CIV64_NATIVE_WINDOWS=1 (since 06 only the run's choice; the Options row admits the subtype) */
static int gw_dev(void)
{
    if (g_gw_dev_set >= 0) {
        return g_gw_dev_set;
    }
    if (g_gw_dev < 0) {
        wchar_t v[8];
        DWORD n = GetEnvironmentVariableW(L"CIV64_NATIVE_WINDOWS", v, 8u);
        g_gw_dev = n == 1u && v[0] == L'1';
    }
    return g_gw_dev;
}

/* MODERN-18 (the map block of 2026-11-03): the developer trace CIV64_NW_TRACE=<file>: the admission's changes with
 * their reason (gw_sync), and w16's events (w16_trace_fn: the map window's fill, what keeps it waiting, the frameless
 * windows, the game screen), one line each with the host time in seconds.  It only observes (w16_int.h's rule); a run
 * without the variable opens nothing. */
extern void (*w16_trace_fn)(const char *kind, uint32_t a, uint32_t b, const char *text);
static FILE *g_gw_trace;
static int g_gw_trace_tried;

static void gw_trace(const char *kind, uint32_t a, uint32_t b, const char *text)
{
    if (g_gw_trace != NULL && strcmp(kind, "palette") != 0 && strcmp(kind, "realize") != 0 &&
        strcmp(kind, "lbitem") != 0) {          /* every frame's colour cycling and the lists' items: not the windows' */
        fprintf(g_gw_trace, "%.3f %s %u %u %s\n", (double)host_now_us() / 1e6, kind, (unsigned)a, (unsigned)b,
                text != NULL ? text : "");
        fflush(g_gw_trace);
    }
}

static void gw_trace_open(void)
{
    wchar_t p[MAX_PATH];
    DWORD n;
    if (g_gw_trace_tried) {
        return;
    }
    g_gw_trace_tried = 1;
    n = GetEnvironmentVariableW(L"CIV64_NW_TRACE", p, MAX_PATH);
    if (n == 0u || n >= MAX_PATH || _wfopen_s(&g_gw_trace, p, L"w") != 0) {
        g_gw_trace = NULL;
        return;
    }
    if (w16_trace_fn == NULL) {
        w16_trace_fn = gw_trace;
    }
    gw_trace("trace", 0u, 0u, "CIV64_NW_TRACE (MODERN-18)");
}

static GwSlot *gw_slot_of(HWND h)
{
    LONG_PTR i = GetWindowLongPtrW(h, GWLP_USERDATA);
    if (i >= 1 && i <= PNWIN_MAX && g_gw[i - 1].key.used && g_gw[i - 1].hwnd == h) {
        return &g_gw[i - 1];
    }
    return NULL;                       /* a stale or foreign window: shows black, does nothing */
}

/* one of the bridge's host windows (the stage's mouse and cursor rules count them as the stage's) */
static int gw_owns(HWND h)
{
    return h != NULL && h != g_hwnd && gw_slot_of(h) != NULL;
}

static int rect_eq(const PresentRect *a, const PresentRect *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b;
}

/* NW-10: a panel's pixels freed */
static void gw_panel_free(GwSlot *s)
{
    if (s->pdc != NULL) {
        if (s->pold != NULL) {
            (void)SelectObject(s->pdc, s->pold);
        }
        (void)DeleteDC(s->pdc);
    }
    if (s->pbm != NULL) {
        (void)DeleteObject(s->pbm);
    }
    s->pdc = NULL;
    s->pbm = NULL;
    s->pold = NULL;
    s->pbits = NULL;
    s->pw = 0;
    s->ph = 0;
}

static void gw_destroy_slot(GwSlot *s)
{
    gw_panel_free(s);                  /* NW-10 */
    if (g_gw_pdrag.on && &g_gw[g_gw_pdrag.slot] == s) {
        g_gw_pdrag.on = 0;             /* NW-10: its drag ends with it */
        gw_outline_hide();
    }
    if (s->hwnd != NULL) {
        HWND h = s->hwnd;
        if (GetCapture() == h && g_hwnd != NULL) {
            (void)SetCapture(g_hwnd);  /* 04: a drag or press goes on with the stage (one mouse owner) */
        }
        if (g_game_menu_wnd == h) {
            /* NW-14: the native menu taken off first (DestroyWindow would destroy it); the next sync attaches it
             * again (game_menu_sync) */
            if (g_game_menu != NULL && GetMenu(h) == g_game_menu) {
                (void)SetMenu(h, NULL);
            }
            g_game_menu_wnd = NULL;
        }
        s->hwnd = NULL;
        g_gw_destroying++;
        if (s->title != NULL) {
            (void)DestroyWindow(s->title);   /* NW-09: its title first (an owned window would go with it anyway) */
            s->title = NULL;
        }
        (void)DestroyWindow(h);
        g_gw_destroying--;
        g_gw_stats.destroyed++;
    }
    memset(s, 0, sizeof *s);
}

static void gw_retire_all(void)
{
    int i;
    int any = 0;
    for (i = 0; i < PNWIN_MAX; i++) {
        if (g_gw[i].key.used) {
            any = 1;
            gw_destroy_slot(&g_gw[i]);
        }
    }
    g_gw_norder = 0;
    g_gw_have_snap = 0;
    g_gw_pcache_ok = 0;                /* NW-10: the next panels render at once */
    gw_outline_hide();                 /* NW-09e */
    if (g_gw_main.on) {
        memset(&g_gw_main, 0, sizeof g_gw_main);   /* NW-08: the stage the desktop again (its bars go at the pump) */
        any = 1;
    }
    if (any && g_hwnd != NULL) {
        (void)InvalidateRect(g_hwnd, NULL, FALSE);   /* the stage shows the windows again */
    }
}

/* NW-09b (docs/native-windows-record.md 15; the user's report of 2026-11-03: World Map and Status "have to be small
 * dialog window title bars"): a captioned window gets the compact title strip (no Windows caption: Windows 11 draws
 * even a tool window's caption 31 pixels high) unless it is the game's main window (its menu) or its Win16 window has a
 * minimize or maximize box: the strip has only a close button, so such a window keeps the normal caption with its
 * buttons. World Map and Status (WS_SYSMENU only) are compact. */
static int gw_compact(const PNWinEntry *e)
{
    return e->chrome == PNWIN_CHROME_CAPTION && !e->has_menu &&
           !((e->style & PNWIN_WS_SYSMENU) != 0u && (e->style & (PNWIN_WS_MINIMIZEBOX | PNWIN_WS_MAXIMIZEBOX)) != 0u);
}

/* the native style of a chrome class (05): the system menu (its icon and the close button) and the minimize / maximize
 * buttons when the Win16 window has them, a sizing frame when it is sizable (pnwin_read's sizable) */
static void gw_style(const PNWinEntry *e, DWORD *style, DWORD *ex)
{
    DWORD s = WS_POPUP | WS_CLIPSIBLINGS;
    *ex = WS_EX_NOACTIVATE;
    switch (e->chrome) {
    case PNWIN_CHROME_CAPTION:
        if (gw_compact(e)) {
            s |= WS_THICKFRAME;        /* NW-09b: the frame only; the strip is its top (WM_NCCALCSIZE), sizing taken
                                          only when the Win16 window is sizable (WM_NCHITTEST) */
            break;
        }
        s |= WS_CAPTION;
        if ((e->style & PNWIN_WS_SYSMENU) != 0u) {
            s |= WS_SYSMENU;
            if ((e->style & PNWIN_WS_MINIMIZEBOX) != 0u) {
                s |= WS_MINIMIZEBOX;
            }
            if ((e->style & PNWIN_WS_MAXIMIZEBOX) != 0u) {
                s |= WS_MAXIMIZEBOX;
            }
        }
        if (e->sizable) {
            s |= WS_THICKFRAME;
        }
        break;
    case PNWIN_CHROME_DIALOG:
        s |= WS_DLGFRAME;
        *ex |= WS_EX_DLGMODALFRAME;
        break;
    case PNWIN_CHROME_BORDER:
        s |= e->sizable ? WS_THICKFRAME : WS_BORDER;
        break;
    default:
        break;
    }
    *style = s;
}

/* ---- NW-09 (docs/native-windows-record.md 15): the title bars of the captioned host windows ----
 * The user's direction of 2026-11-03: no icon, the title text centred. Windows draws a caption's text left-aligned and
 * has no option to centre it; it also drops leading spaces and invisible characters (the experiment of 2026-11-03: no
 * padding moves the text), and drawing into the non-client area does not show (DWM draws the caption). So the caption's
 * own text and icon are hidden (SetWindowThemeAttribute: WTNCA_NODRAWCAPTION, _NODRAWICON, _NOSYSMENU), the frame, the
 * caption's background, its buttons, the border and the shadow staying Windows' own, and the text is drawn by a small
 * click-through layered window over the caption (owned by the host window, just above it in the z-order): the caption
 * font of the window's DPI (NONCLIENTMETRICS lfCaptionFont; lfSmCaptionFont for the small caption of a tool window,
 * gw_small_caption; grey-scale antialiased), centred on the visible frame (DWM's
 * extended frame bounds) and vertically in the title bar (WM_GETTITLEBARINFOEX), kept left of the caption buttons, cut
 * with an ellipsis when narrow; the colour of Windows' caption text (measured on Windows 11 build 26100, 2026-11-03:
 * light black, dark white, inactive the same at 40 % on the caption's background, which gives the measured #919191 on
 * #F3F3F3 and #797979 on #202020), the accent colour's black or white for an accented active caption, the high-contrast
 * caption colours, and Modern's caption text (MODERN-17's chrome) while the stage shows it. Where the theme cannot hide
 * the caption's text (no visual styles), the native caption stays as it is, without its icon. */
static HFONT g_gw_tfont[2];            /* the caption font [0] and the small caption font [1] at g_gw_tfont_dpi
                                          (grey-scale antialiased) */
static UINT g_gw_tfont_dpi[2];
static HFONT g_gw_sfont;               /* NW-09b: the strip's font (the small caption font, made to fit) */
static UINT g_gw_sfont_dpi;
static int32_t g_gw_sfont_h;
static HFONT g_gw_gfont;               /* NW-09b: the close glyph's font (Segoe Fluent Icons / MDL2 Assets), g_gw_gfont_dpi */
static UINT g_gw_gfont_dpi;
static int g_gw_gfont_none;            /* neither installed: the glyph drawn with lines */
static int g_gw_theming;               /* re-entry guard (SetWindowTheme sends WM_THEMECHANGED to the stage) */

static LRESULT CALLBACK gw_title_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_NCHITTEST:
        return HTTRANSPARENT;          /* the caption beneath takes the mouse */
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    default:
        return DefWindowProcW(h, msg, w, l);
    }
}

/* the title bars' mode: 2 Modern's chrome (the stage's, modern_chrome_check), 1 dark, 0 light */
static int gw_chrome_mode(void)
{
    return g_modern_chrome == 1 ? 2 : (g_dark ? 1 : 0);
}

/* a captioned host window's frame in mode m: dark or light as the stage's (theme_window), and on Windows 11 Modern's
 * caption, border and text colours while the stage has them (the same values as modern_chrome_check's) */
static void gw_chrome_window(HWND h, int m)
{
    theme_window(h, m != 0);
    if (g_os_build >= 22000u) {
        COLORREF def = (COLORREF)MODERN_DWM_DEFAULT;
        COLORREF caption = RGB(13, 16, 18);
        COLORREF border = RGB(200, 166, 105);
        COLORREF text = RGB(244, 237, 217);
        (void)DwmSetWindowAttribute(h, MODERN_DWM_CAPTION, m == 2 ? &caption : &def, sizeof caption);
        (void)DwmSetWindowAttribute(h, MODERN_DWM_BORDER, m == 2 ? &border : &def, sizeof border);
        (void)DwmSetWindowAttribute(h, MODERN_DWM_TEXT, m == 2 ? &text : &def, sizeof text);
    }
}

/* NW-10: a panel's frame in its look (Workbench 1.x, GEM): on Windows 11 square corners and the border in the page's
 * black pen, as those systems draw a window's outline */
static void gw_panel_chrome(HWND h, const GwSlot *s)
{
    if (s->look != PNWIN_LOOK_SYSTEM && g_os_build >= 22000u) {
        DWORD corner = 1u;             /* DWMWCP_DONOTROUND */
        uint32_t k = s->pens[PNWIN_PEN_BLACK];
        COLORREF border = RGB((k >> 16) & 255u, (k >> 8) & 255u, k & 255u);
        (void)DwmSetWindowAttribute(h, 33u /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof corner);
        (void)DwmSetWindowAttribute(h, MODERN_DWM_BORDER, &border, sizeof border);
    }
}

/* the caption text's colour (0x00BBGGRR) and opacity for an active or inactive caption in mode m */
static COLORREF gw_title_color(int active, int m, int *opacity)
{
    HIGHCONTRASTW hc;
    DWORD prevalence = 0u;
    DWORD n = sizeof prevalence;
    *opacity = 255;
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0u) && (hc.dwFlags & HCF_HIGHCONTRASTON) != 0u) {
        return GetSysColor(active ? COLOR_CAPTIONTEXT : COLOR_INACTIVECAPTIONTEXT);
    }
    if (m == 2 && g_os_build >= 22000u) {
        if (!active) {
            *opacity = 102;
        }
        return RGB(244, 237, 217);
    }
    if (active && m != 2 &&
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"ColorPrevalence", RRF_RT_REG_DWORD,
                     NULL, &prevalence, &n) == ERROR_SUCCESS && prevalence == 1u) {
        DWORD c = 0u;
        BOOL opaque = FALSE;
        if (DwmGetColorizationColor(&c, &opaque) == S_OK) {   /* an accented caption: black or white on it */
            uint32_t r = (c >> 16) & 255u;
            uint32_t g = (c >> 8) & 255u;
            uint32_t b = c & 255u;
            return (r * 299u + g * 587u + b * 114u) / 1000u > 160u ? RGB(0, 0, 0) : RGB(255, 255, 255);
        }
    }
    if (!active) {
        *opacity = 102;                /* 40 % */
    }
    return m != 0 ? RGB(255, 255, 255) : RGB(0, 0, 0);
}

/* the non-client metrics at dpi (the caption fonts scaled when only the system's are available). 0 when none */
static int gw_ncm(UINT dpi, NONCLIENTMETRICSW *ncm)
{
    memset(ncm, 0, sizeof *ncm);
    ncm->cbSize = sizeof *ncm;
    if (!SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof *ncm, ncm, 0u, dpi)) {
        memset(ncm, 0, sizeof *ncm);
        ncm->cbSize = sizeof *ncm;
        if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof *ncm, ncm, 0u)) {
            return 0;
        }
        ncm->lfCaptionFont.lfHeight = MulDiv(ncm->lfCaptionFont.lfHeight, (int)dpi, 96);
        ncm->lfSmCaptionFont.lfHeight = MulDiv(ncm->lfSmCaptionFont.lfHeight, (int)dpi, 96);
    }
    return 1;
}

/* the caption font (sm: the small caption's, lfSmCaptionFont) at dpi, for the title window */
static HFONT gw_title_font(UINT dpi, int sm)
{
    NONCLIENTMETRICSW ncm;
    LOGFONTW *lf;
    sm = sm != 0;
    if (g_gw_tfont[sm] != NULL && g_gw_tfont_dpi[sm] == dpi) {
        return g_gw_tfont[sm];
    }
    if (g_gw_tfont[sm] != NULL) {
        (void)DeleteObject(g_gw_tfont[sm]);
        g_gw_tfont[sm] = NULL;
    }
    if (!gw_ncm(dpi, &ncm)) {
        return NULL;
    }
    lf = sm ? &ncm.lfSmCaptionFont : &ncm.lfCaptionFont;
    lf->lfQuality = ANTIALIASED_QUALITY;   /* grey-scale: its coverage is the alpha */
    g_gw_tfont[sm] = CreateFontIndirectW(lf);
    g_gw_tfont_dpi[sm] = dpi;
    return g_gw_tfont[sm];
}

/* the visible frame of a window (DWM's extended frame bounds; the window rectangle without DWM) */
static void gw_ext(HWND h, PresentRect *out)
{
    RECT r;
    if (DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r) != S_OK || r.right <= r.left) {
        (void)GetWindowRect(h, &r);
    }
    out->l = r.left;
    out->t = r.top;
    out->r = r.right;
    out->b = r.bottom;
}

/* the title directly above its host window (an owned window: never below it; not above the windows above it) */
static void gw_title_z(const GwSlot *s)
{
    HWND above;
    if (s->title == NULL || s->hwnd == NULL || !IsWindowVisible(s->title)) {
        return;
    }
    above = GetWindow(s->hwnd, GW_HWNDPREV);
    if (above == s->title) {
        return;
    }
    (void)SetWindowPos(s->title, above != NULL ? above : HWND_TOP, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

/* the caption's own text and icon hidden and the title window made (a captioned host window, at its creation) */
static void gw_title_make(GwSlot *s)
{
    WTA_OPTIONS o;
    o.dwFlags = WTNCA_NODRAWCAPTION | WTNCA_NODRAWICON | WTNCA_NOSYSMENU;
    o.dwMask = o.dwFlags;
    s->text_hidden = 0;
    if (g_gw_title_class && IsAppThemed() && SetWindowThemeAttribute(s->hwnd, WTA_NONCLIENT, &o, sizeof o) == S_OK) {
        s->title = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                   GW_TITLE_CLASS, L"", WS_POPUP, 0, 0, 1, 1, s->hwnd, NULL, GetModuleHandleW(NULL),
                                   NULL);
        s->text_hidden = s->title != NULL;
    }
    if (!s->text_hidden) {
        o.dwFlags = WTNCA_NODRAWICON | WTNCA_NOSYSMENU;   /* no title window: the caption's own text, no icon */
        o.dwMask = WTNCA_NODRAWCAPTION | WTNCA_NODRAWICON | WTNCA_NOSYSMENU;
        (void)SetWindowThemeAttribute(s->hwnd, WTA_NONCLIENT, &o, sizeof o);
    }
}

/* the title drawn where the host window's caption is now (force: also when nothing seems changed) */
static void gw_title(GwSlot *s, int force)
{
    TITLEBARINFOEX ti;
    PresentRect ext;
    RECT r;
    UINT dpi;
    HFONT font;
    wchar_t text[128];
    int k;
    int m;
    int op;
    int32_t btn;
    int32_t avail = 0;
    int32_t tw = 0;
    int32_t x;
    COLORREF col;
    if (s->compact) {
        if (s->shown && s->hwnd != NULL && IsWindowVisible(s->hwnd)) {
            gw_close_check(s);         /* NW-09b: no stale red close button */
            gw_strip_paint(s);         /* the strip's title, state and colours */
        } else {
            s->close_hot = 0;          /* hidden: no hover */
        }
        return;
    }
    if (s->title == NULL) {
        return;
    }
    if (!s->shown || s->hwnd == NULL || !IsWindowVisible(s->hwnd)) {
        if (IsWindowVisible(s->title)) {
            (void)ShowWindow(s->title, SW_HIDE);
        }
        memset(&s->tdrawn, 0, sizeof s->tdrawn);
        return;
    }
    gw_ext(s->hwnd, &ext);
    memset(&ti, 0, sizeof ti);
    ti.cbSize = sizeof ti;
    (void)SendMessageW(s->hwnd, WM_GETTITLEBARINFOEX, 0, (LPARAM)&ti);
    r.top = ext.t;
    r.bottom = ti.rcTitleBar.bottom;
    if (r.bottom <= r.top) {
        POINT o;
        o.x = 0;
        o.y = 0;
        (void)ClientToScreen(s->hwnd, &o);
        r.bottom = o.y;
    }
    btn = ext.r;
    for (k = 2; k <= 5; k++) {         /* the caption buttons: minimize, maximize, help, close */
        if ((ti.rgstate[k] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)) == 0u &&
            ti.rgrect[k].right > ti.rgrect[k].left && ti.rgrect[k].left < btn) {
            btn = ti.rgrect[k].left;
        }
    }
    dpi = GetDpiForWindow(s->hwnd);
    if (dpi == 0u) {
        dpi = 96u;
    }
    font = gw_title_font(dpi, (s->exstyle & WS_EX_TOOLWINDOW) != 0u);
    if (MultiByteToWideChar(1252, 0, s->text, -1, text, 128) <= 0) {
        text[0] = L'\0';
    }
    {
        HDC dc = GetDC(NULL);
        if (dc != NULL) {
            SIZE sz;
            HGDIOBJ old = font != NULL ? SelectObject(dc, font) : NULL;
            if (GetTextExtentPoint32W(dc, text, (int)wcslen(text), &sz)) {
                tw = sz.cx;
            }
            if (old != NULL) {
                (void)SelectObject(dc, old);
            }
            ReleaseDC(NULL, dc);
        }
    }
    x = pnwin_title_x(ext.l, ext.r, btn, tw, MulDiv(10, (int)dpi, 96), &avail);
    r.left = x;
    r.right = x + avail;
    m = gw_chrome_mode();
    col = gw_title_color(s->active, m, &op);
    if (!force && EqualRect(&r, &s->tdrawn) && s->tactive == s->active && s->tmode == m && s->tdpi == dpi &&
        s->tcolor == col && s->topacity == op && IsWindowVisible(s->title)) {
        gw_title_z(s);
        return;
    }
    s->tdrawn = r;
    s->tactive = s->active;
    s->tmode = m;
    s->tdpi = dpi;
    s->text_w = tw;
    s->tcolor = col;
    s->topacity = op;
    if (avail <= 0 || r.bottom <= r.top || text[0] == L'\0') {
        if (IsWindowVisible(s->title)) {
            (void)ShowWindow(s->title, SW_HIDE);
        }
        return;
    }
    {
        int32_t w = r.right - r.left;
        int32_t h = r.bottom - r.top;
        BITMAPINFO bi;
        uint32_t *px = NULL;
        HDC sdc = GetDC(NULL);
        HDC mdc = sdc != NULL ? CreateCompatibleDC(sdc) : NULL;
        HBITMAP bm;
        memset(&bi, 0, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        bm = mdc != NULL ? CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0) : NULL;
        if (bm != NULL && px != NULL) {
            HGDIOBJ obm = SelectObject(mdc, bm);
            HGDIOBJ of = font != NULL ? SelectObject(mdc, font) : NULL;
            RECT tr;
            POINT pos;
            POINT src;
            SIZE size;
            BLENDFUNCTION bf;
            int32_t i;
            uint32_t cr = GetRValue(col);
            uint32_t cg = GetGValue(col);
            uint32_t cb = GetBValue(col);
            memset(px, 0, (size_t)w * (size_t)h * 4u);
            tr.left = 0;
            tr.top = 0;
            tr.right = w;
            tr.bottom = h;
            (void)SetBkMode(mdc, TRANSPARENT);
            (void)SetTextColor(mdc, RGB(255, 255, 255));
            (void)DrawTextW(mdc, text, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
            GdiFlush();
            for (i = 0; i < w * h; i++) {      /* white text on black: its coverage is the alpha (premultiplied) */
                uint32_t v = px[i];
                uint32_t a = (v >> 16) & 255u;
                if (((v >> 8) & 255u) > a) {
                    a = (v >> 8) & 255u;
                }
                if ((v & 255u) > a) {
                    a = v & 255u;
                }
                a = a * (uint32_t)op / 255u;
                px[i] = (a << 24) | ((cr * a / 255u) << 16) | ((cg * a / 255u) << 8) | (cb * a / 255u);
            }
            pos.x = r.left;
            pos.y = r.top;
            src.x = 0;
            src.y = 0;
            size.cx = w;
            size.cy = h;
            bf.BlendOp = AC_SRC_OVER;
            bf.BlendFlags = 0;
            bf.SourceConstantAlpha = 255;
            bf.AlphaFormat = AC_SRC_ALPHA;
            (void)UpdateLayeredWindow(s->title, sdc, &pos, &size, mdc, &src, 0, &bf, ULW_ALPHA);
            if (of != NULL) {
                (void)SelectObject(mdc, of);
            }
            (void)SelectObject(mdc, obm);
            g_gw_stats.titles++;
        }
        if (bm != NULL) {
            (void)DeleteObject(bm);
        }
        if (mdc != NULL) {
            (void)DeleteDC(mdc);
        }
        if (sdc != NULL) {
            ReleaseDC(NULL, sdc);
        }
    }
    if (!IsWindowVisible(s->title)) {
        (void)ShowWindow(s->title, SW_SHOWNA);
    }
    gw_title_z(s);
}

/* ---- NW-09b (docs/native-windows-record.md 15): the compact title strip ----
 * The user's report of 2026-11-03 ("World Map and Status title bars enlarged again, they have to be small dialog
 * window title bars"): Windows 11 draws every caption, a tool window's too, 31 pixels high at 96 DPI (the experiment of
 * 2026-11-03), so a compact window has no Windows caption: its style is the sizing frame alone (WS_THICKFRAME, which
 * keeps Windows 11's border, rounded corners and shadow; the measured visible frame starts at the window's top), its
 * top non-client part is made gw_cap_px high (WM_NCCALCSIZE: 19 pixels at 96 DPI, the Win16 caption's rows) and drawn
 * here (WM_NCPAINT, WM_NCACTIVATE, WM_PRINT): the caption's colours (Windows 11's light #F3F3F3 / dark #202020, the
 * accent colour on an active caption when Windows shows it on title bars, the high-contrast caption colours, Modern's
 * chrome), the title in the small caption font (lfSmCaptionFont, made smaller when it would not fit) centred on the
 * visible frame (pnwin_title_x, kept left of the close button), the inactive text at 40 % over the background as
 * Windows draws it, and a close button with Windows 11's glyph (Segoe Fluent Icons or MDL2 Assets U+E8BB; two lines
 * without them), red when the pointer is over it, darker while pressed; the close acts on the release over it. The
 * hit test gives the strip's parts (HTCAPTION, HTCLOSE, the top sizing edge when sizable) to the Win16 parts as
 * before; a right click on the strip opens the Win16 window's system menu. The visible frame (DWM's extended frame
 * bounds) stays the snapping edge. */
/* FORUM-63 (N1; docs/forum-63-record.md; a tester's report on v1.3 with two screenshots, Windows 7 with Aero: "cuts
 * off the tops of small windows, such as the World map and Status windows"): before Windows 10 the frame Windows
 * draws around a sizing-frame window is visible on all four sides (Aero's glass, Windows 8's coloured frame, the
 * Basic and Classic frames), and DWM draws its top part over the top of the non-client area: the strip, drawn from
 * the window's top, lost its upper rows under it (the title and the close glyph cut). There ("thick"): the frame's
 * own top part (gw_ftop: what Windows' WM_NCCALCSIZE takes) stays Windows', the strip lies below it, right above
 * the client and as wide as it, GW_CAP_THICK_PX high so that the frame and the strip together are the 23 rows the
 * Win16 frame and caption have at 1:1 (8 + 15 at 96 DPI: a window at the screen's top is not moved down and the
 * Status strip is not under the World Map's bottom frame). Windows 10 and 11 are unchanged (the frame's top is not
 * drawn there: the visible frame starts at the window's top). g_gw_thick_set (tests, CIV64_GW_THICK=1 in a probe)
 * forces the rule on a newer Windows. */
#define GW_CAP_THICK_PX 15
static int g_gw_thick = -1;            /* the system's answer (RtlGetVersion: before Windows 10), -1 not asked yet */
static int g_gw_thick_set = -1;        /* tests: 0 / 1 forced, -1 the system's */
static int gw_thick(void)
{
    if (g_gw_thick_set >= 0) {
        return g_gw_thick_set;
    }
    if (g_gw_thick < 0) {
        typedef LONG(WINAPI * VersionFn)(OSVERSIONINFOW *);
        OSVERSIONINFOW v;
        wchar_t e[4];
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        VersionFn fn = nt != NULL ? (VersionFn)GetProcAddress(nt, "RtlGetVersion") : NULL;
        memset(&v, 0, sizeof v);
        v.dwOSVersionInfoSize = sizeof v;
        g_gw_thick = fn != NULL && fn(&v) == 0 && v.dwMajorVersion != 0u && v.dwMajorVersion < 10u;
        if (GetEnvironmentVariableW(L"CIV64_GW_THICK", e, 4u) == 1u && e[0] == L'1') {
            g_gw_thick = 1;            /* a probe on a newer Windows */
        }
    }
    return g_gw_thick;
}

static int32_t gw_cap_px(UINT dpi)
{
    return MulDiv(gw_thick() ? GW_CAP_THICK_PX : GW_CAP_PX, dpi != 0u ? (int)dpi : 96, 96);
}

/* FORUM-63: the top part of the frame Windows draws above the strip of a compact window of that style (0 on Windows
 * 10 and 11): the sizing frame's own height, as AdjustWindowRectEx and Windows' WM_NCCALCSIZE have it */
static LONG gw_ftop(DWORD style, DWORD ex, UINT dpi)
{
    RECT r;
    if (!gw_thick()) {
        return 0;
    }
    SetRectEmpty(&r);
    if (dpi == 0u || !AdjustWindowRectExForDpi(&r, style, FALSE, ex, dpi)) {
        (void)AdjustWindowRectEx(&r, style, FALSE, ex);
    }
    return r.top < 0 ? -r.top : 0;
}

static UINT gw_dpi_of(HWND h)
{
    UINT dpi = h != NULL ? GetDpiForWindow(h) : 0u;
    return dpi != 0u ? dpi : 96u;
}

/* the strip's place now (screen): the visible frame's width from its top to the client's top, and its close button's
 * (empty without the Win16 system menu). 0 when there is none */
static int gw_strip_at(const GwSlot *s, RECT *strip, RECT *close)
{
    PresentRect ext;
    RECT cr;
    POINT o;
    o.x = 0;
    o.y = 0;
    SetRectEmpty(close);
    if (s == NULL || !s->compact || s->hwnd == NULL || !GetClientRect(s->hwnd, &cr) || !ClientToScreen(s->hwnd, &o)) {
        return 0;
    }
    gw_ext(s->hwnd, &ext);
    strip->left = ext.l;
    strip->right = ext.r;
    strip->top = ext.t;
    strip->bottom = o.y;
    if (gw_thick()) {
        /* FORUM-63: below the frame's own top part, as wide as the client (Windows draws the frame around it) */
        RECT wr;
        LONG cap = gw_cap_px(gw_dpi_of(s->hwnd));
        strip->left = o.x;
        strip->right = o.x + cr.right;
        strip->top = o.y - cap;
        if (GetWindowRect(s->hwnd, &wr) && strip->top < wr.top) {
            strip->top = wr.top;
        }
    }
    if (strip->bottom <= strip->top || strip->right <= strip->left) {
        return 0;
    }
    if (s->sysbox) {
        int32_t bw = MulDiv(GW_CLOSE_PX, (int)gw_dpi_of(s->hwnd), 96);
        close->right = strip->right;
        close->left = strip->right - bw > strip->left ? strip->right - bw : strip->left;
        close->top = strip->top;
        close->bottom = strip->bottom;
    }
    return 1;
}

/* the strip's background (0x00BBGGRR) for an active or inactive caption in mode m (gw_chrome_mode) */
static COLORREF gw_strip_bg(int active, int m)
{
    HIGHCONTRASTW hc;
    DWORD prevalence = 0u;
    DWORD n = sizeof prevalence;
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0u) && (hc.dwFlags & HCF_HIGHCONTRASTON) != 0u) {
        return GetSysColor(active ? COLOR_ACTIVECAPTION : COLOR_INACTIVECAPTION);
    }
    if (m == 2 && g_os_build >= 22000u) {
        return RGB(13, 16, 18);        /* Modern's caption (gw_chrome_window) */
    }
    if (active && m != 2 &&
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"ColorPrevalence", RRF_RT_REG_DWORD,
                     NULL, &prevalence, &n) == ERROR_SUCCESS && prevalence == 1u) {
        DWORD c = 0u;
        BOOL opaque = FALSE;
        if (DwmGetColorizationColor(&c, &opaque) == S_OK) {   /* the accent colour on an active title bar */
            return RGB((c >> 16) & 255u, (c >> 8) & 255u, c & 255u);
        }
    }
    if (m != 0) {
        return RGB(32, 32, 32);        /* the dark caption (measured #202020) */
    }
    return g_os_build >= 22000u ? RGB(243, 243, 243) : RGB(255, 255, 255);   /* light: Windows 11's, Windows 10's */
}

/* colour a at opacity op (0..255) over b */
static COLORREF gw_blend(COLORREF a, COLORREF b, int op)
{
    return RGB((GetRValue(a) * op + GetRValue(b) * (255 - op)) / 255, (GetGValue(a) * op + GetGValue(b) * (255 - op)) / 255,
               (GetBValue(a) * op + GetBValue(b) * (255 - op)) / 255);
}

/* the strip's font at dpi for a strip h pixels high: the small caption font, made smaller when its cell is taller
 * than h - 2 */
static HFONT gw_strip_font(UINT dpi, int32_t h)
{
    NONCLIENTMETRICSW ncm;
    LOGFONTW lf;
    int32_t th = 0;
    HDC dc;
    if (g_gw_sfont != NULL && g_gw_sfont_dpi == dpi && g_gw_sfont_h == h) {
        return g_gw_sfont;
    }
    if (g_gw_sfont != NULL) {
        (void)DeleteObject(g_gw_sfont);
        g_gw_sfont = NULL;
    }
    if (!gw_ncm(dpi, &ncm)) {
        return NULL;
    }
    lf = ncm.lfSmCaptionFont;
    g_gw_sfont = CreateFontIndirectW(&lf);
    g_gw_sfont_dpi = dpi;
    g_gw_sfont_h = h;
    dc = g_gw_sfont != NULL ? GetDC(NULL) : NULL;
    if (dc != NULL) {
        TEXTMETRICW tm;
        HGDIOBJ o = SelectObject(dc, g_gw_sfont);
        if (GetTextMetricsW(dc, &tm)) {
            th = tm.tmHeight;
        }
        (void)SelectObject(dc, o);
        ReleaseDC(NULL, dc);
    }
    if (th > h - 2 && h > 4 && lf.lfHeight != 0) {
        LONG a = lf.lfHeight < 0 ? -lf.lfHeight : lf.lfHeight;
        a = (LONG)MulDiv((int)a, (int)(h - 2), (int)th);
        lf.lfHeight = lf.lfHeight < 0 ? -(a > 1 ? a : 1) : (a > 1 ? a : 1);
        (void)DeleteObject(g_gw_sfont);
        g_gw_sfont = CreateFontIndirectW(&lf);
    }
    return g_gw_sfont;
}

/* the close glyph's font at dpi (Windows 11's caption glyphs), NULL when neither icon font is installed */
static HFONT gw_glyph_font(UINT dpi)
{
    static const wchar_t *const faces[2] = {L"Segoe Fluent Icons", L"Segoe MDL2 Assets"};
    int k;
    if (g_gw_gfont != NULL && g_gw_gfont_dpi == dpi) {
        return g_gw_gfont;
    }
    if (g_gw_gfont != NULL) {
        (void)DeleteObject(g_gw_gfont);
        g_gw_gfont = NULL;
    }
    g_gw_gfont_dpi = dpi;
    if (g_gw_gfont_none) {
        return NULL;
    }
    for (k = 0; k < 2 && g_gw_gfont == NULL; k++) {
        LOGFONTW lf;
        HFONT f;
        HDC dc;
        memset(&lf, 0, sizeof lf);
        lf.lfHeight = -MulDiv(10, (int)dpi, 96);
        lf.lfCharSet = DEFAULT_CHARSET;
        (void)wcscpy_s(lf.lfFaceName, LF_FACESIZE, faces[k]);
        f = CreateFontIndirectW(&lf);
        dc = f != NULL ? GetDC(NULL) : NULL;
        if (dc != NULL) {
            wchar_t got[LF_FACESIZE];
            HGDIOBJ o = SelectObject(dc, f);
            if (GetTextFaceW(dc, LF_FACESIZE, got) > 0 && _wcsicmp(got, faces[k]) == 0) {
                g_gw_gfont = f;        /* installed (not a substitute) */
            }
            (void)SelectObject(dc, o);
            ReleaseDC(NULL, dc);
        }
        if (f != NULL && g_gw_gfont != f) {
            (void)DeleteObject(f);
        }
    }
    g_gw_gfont_none = g_gw_gfont == NULL;
    return g_gw_gfont;
}

/* NW-10: a w x h rectangle of a 32-bit strip filled with one XRGB colour (clipped to the strip) */
static void gw_px_fill(uint32_t *px, int32_t pw, int32_t ph, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c)
{
    int32_t r;
    int32_t k;
    int32_t x1 = x + w;
    int32_t y1 = y + h;
    x = x < 0 ? 0 : x;
    y = y < 0 ? 0 : y;
    x1 = x1 > pw ? pw : x1;
    y1 = y1 > ph ? ph : y1;
    for (r = y; r < y1; r++) {
        for (k = x; k < x1; k++) {
            px[(size_t)r * (size_t)pw + (size_t)k] = c & 0xFFFFFFu;
        }
    }
}

/* NW-10 (docs/native-windows-record.md 16): the strip of an Amiga or Atari ST panel in its page's look, drawn into the
 * strip's pixels (w x h, top-down XRGB): the page's pens and its own font (pnwin_panel_title, the page's font 1 at one
 * Amiga pixel per u x u, u = h / 9, nearest), the title centred as NW-09's (pnwin_title_x). Workbench 1.x (Amiga): the
 * drag bar in the light pen with black text while active, the dark pen with light text while inactive, a black line
 * under it. GEM (Atari ST): a black outline; while active the mover bar's dotted pattern with the title on a light box;
 * inactive plain light with the dark pen's text. *tx, *avail, *tw as gw_strip_draw keeps them. 0: not drawn (no page
 * font; the caller draws the system strip) */
static int gw_strip_look(const GwSlot *s, uint32_t *px, int32_t w, int32_t h, int32_t sx, int32_t *tx, int32_t *avail,
                         int32_t *tw)
{
    static uint32_t t1[256 * 12];
    uint32_t light = s->pens[PNWIN_PEN_LIGHT];
    uint32_t dark = s->pens[PNWIN_PEN_DARK];
    uint32_t black = s->pens[PNWIN_PEN_BLACK];
    uint32_t paper;
    uint32_t ink;
    int32_t u = h / 9 > 1 ? h / 9 : 1;
    int32_t t1w = 0;
    int32_t gw;
    int32_t x0;
    int32_t y0;
    int32_t r;
    int32_t k;
    int32_t line = u;
    if (w < 1 || h < 1) {
        return 0;
    }
    if (s->look == PNWIN_LOOK_GEM) {
        paper = light;
        ink = s->active ? black : dark;
    } else {
        paper = s->active ? light : dark;
        ink = s->active ? black : light;
    }
    if (!pnwin_panel_title(s->look, s->text, ink, paper, t1, 256, 12, &t1w) || t1w < 0) {
        return 0;
    }
    t1w = t1w > 256 ? 256 : t1w;
    gw = t1w * u;
    *tw = gw;
    gw_px_fill(px, w, h, 0, 0, w, h, paper);
    if (s->look == PNWIN_LOOK_GEM) {
        if (s->active) {
            for (r = line; r < h - line; r++) {          /* the mover bar's dotted pattern (one dot per u x u) */
                for (k = line; k < w - line; k++) {
                    if ((((k / u) + (r / u)) & 1) == 0) {
                        px[(size_t)r * (size_t)w + (size_t)k] = black & 0xFFFFFFu;
                    }
                }
            }
        }
        gw_px_fill(px, w, h, 0, 0, w, line, black);           /* the outline */
        gw_px_fill(px, w, h, 0, h - line, w, line, black);
        gw_px_fill(px, w, h, 0, 0, line, h, black);
        gw_px_fill(px, w, h, w - line, 0, line, h, black);
    } else {
        gw_px_fill(px, w, h, 0, h - line, w, line, black);    /* the line under the drag bar */
    }
    x0 = pnwin_title_x(sx, sx + w, sx + w, gw, 4 * u, avail) - sx;
    *tx = sx + x0;
    y0 = (h - (s->look == PNWIN_LOOK_GEM ? 0 : line) - 12 * u) / 2;
    if (s->look == PNWIN_LOOK_GEM && s->active && *avail > 0) {
        gw_px_fill(px, w, h, x0 - 2 * u, line, *avail + 4 * u, h - 2 * line, light);   /* the title's light box */
    }
    for (r = 0; r < 12 * u; r++) {
        int32_t yy = y0 + r;
        if (yy < 0 || yy >= h - line || (s->look == PNWIN_LOOK_GEM && yy < line)) {
            continue;
        }
        for (k = 0; k < *avail; k++) {
            uint32_t c = t1[(size_t)(r / u) * 256u + (size_t)(k / u)];
            if (c == ink) {
                px[(size_t)yy * (size_t)w + (size_t)(x0 + k)] = ink & 0xFFFFFFu;
            }
        }
    }
    return 1;
}

/* the strip of slot s drawn into dc at (x, y) (its own place: the strip at sx, sy on the screen, w x h); the state kept
 * for hw_native_windows_title */
static void gw_strip_draw(GwSlot *s, HDC dc, int32_t x, int32_t y, const RECT *st, const RECT *cl)
{
    int32_t w = st->right - st->left;
    int32_t h = st->bottom - st->top;
    UINT dpi = gw_dpi_of(s->hwnd);
    int m = gw_chrome_mode();
    int op;
    COLORREF fg = gw_title_color(s->active, m, &op);
    COLORREF bg = gw_strip_bg(s->active, m);
    COLORREF tc = gw_blend(fg, bg, op);
    HFONT font = gw_strip_font(dpi, h);
    wchar_t text[128];
    int32_t tw = 0;
    int32_t avail = 0;
    int32_t tx = 0;
    int32_t btn = !IsRectEmpty(cl) ? cl->left : st->right;
    BITMAPINFO bi;
    void *px = NULL;
    HDC mdc;
    HBITMAP bm;
    if (MultiByteToWideChar(1252, 0, s->text, -1, text, 128) <= 0) {
        text[0] = L'\0';
    }
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    mdc = CreateCompatibleDC(dc);
    bm = mdc != NULL ? CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &px, NULL, 0) : NULL;
    if (bm == NULL || px == NULL) {
        if (mdc != NULL) {
            (void)DeleteDC(mdc);
        }
        return;
    }
    {
        HGDIOBJ obm = SelectObject(mdc, bm);
        HGDIOBJ of = font != NULL ? SelectObject(mdc, font) : NULL;
        HBRUSH br = CreateSolidBrush(bg);
        RECT r;
        SIZE sz;
        int looked = 0;
        r.left = 0;
        r.top = 0;
        r.right = w;
        r.bottom = h;
        if (s->look != PNWIN_LOOK_SYSTEM && gw_strip_look(s, (uint32_t *)px, w, h, st->left, &tx, &avail, &tw)) {
            uint32_t paper = s->look == PNWIN_LOOK_GEM || s->active ? s->pens[PNWIN_PEN_LIGHT] : s->pens[PNWIN_PEN_DARK];
            looked = 1;                /* NW-10: the panel's page look; no close button (no system menu) */
            bg = RGB((paper >> 16) & 255u, (paper >> 8) & 255u, paper & 255u);   /* kept as the strip's paper */
        }
        if (br != NULL) {
            if (!looked) {
                (void)FillRect(mdc, &r, br);
            }
            (void)DeleteObject(br);
        }
        if (!looked) {
            if (GetTextExtentPoint32W(mdc, text, (int)wcslen(text), &sz)) {
                tw = sz.cx;
            }
            tx = pnwin_title_x(st->left, st->right, btn, tw, MulDiv(10, (int)dpi, 96), &avail);
            (void)SetBkMode(mdc, TRANSPARENT);
            if (avail > 0 && text[0] != L'\0') {
                r.left = tx - st->left;
                r.right = r.left + avail;
                (void)SetTextColor(mdc, tc);
                (void)DrawTextW(mdc, text, -1, &r,
                                DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
            }
        }
        if (!looked && !IsRectEmpty(cl)) {
            int pressed = s->close_down && s->close_in;
            int hot = !s->close_down && s->close_hot;
            COLORREF gc = tc;
            RECT c;
            c.left = cl->left - st->left;
            c.right = cl->right - st->left;
            c.top = 0;
            c.bottom = h;
            if (pressed || hot) {
                HBRUSH red = CreateSolidBrush(pressed ? gw_blend(RGB(196, 43, 28), bg, 230) : RGB(196, 43, 28));
                if (red != NULL) {
                    (void)FillRect(mdc, &c, red);   /* Windows 11's close: #C42B1C, 90 % while pressed */
                    (void)DeleteObject(red);
                }
                gc = RGB(255, 255, 255);
            }
            {
                HFONT gf = gw_glyph_font(dpi);
                if (gf != NULL) {
                    HGDIOBJ o = SelectObject(mdc, gf);
                    (void)SetTextColor(mdc, gc);
                    (void)DrawTextW(mdc, L"\xE8BB", 1, &c, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
                    (void)SelectObject(mdc, o);
                } else {
                    HPEN pen = CreatePen(PS_SOLID, 1, gc);
                    int32_t k = MulDiv(4, (int)dpi, 96);
                    int32_t cx = (c.left + c.right) / 2;
                    int32_t cy = h / 2;
                    if (pen != NULL) {
                        HGDIOBJ o = SelectObject(mdc, pen);
                        (void)MoveToEx(mdc, cx - k, cy - k, NULL);
                        (void)LineTo(mdc, cx + k + 1, cy + k + 1);
                        (void)MoveToEx(mdc, cx + k, cy - k, NULL);
                        (void)LineTo(mdc, cx - k - 1, cy + k + 1);
                        (void)SelectObject(mdc, o);
                        (void)DeleteObject(pen);
                    }
                }
            }
        }
        (void)BitBlt(dc, x, y, w, h, mdc, 0, 0, SRCCOPY);
        if (of != NULL) {
            (void)SelectObject(mdc, of);
        }
        (void)SelectObject(mdc, obm);
    }
    (void)DeleteObject(bm);
    (void)DeleteDC(mdc);
    s->tdrawn.left = tx;
    s->tdrawn.right = tx + avail;
    s->tdrawn.top = st->top;
    s->tdrawn.bottom = st->bottom;
    s->tactive = s->active;
    s->tmode = m;
    s->tdpi = dpi;
    s->text_w = tw;
    s->tcolor = fg;
    s->topacity = op;
    s->sbg = bg;
    s->cap = h;
    g_gw_stats.titles++;
}

/* the strip of slot s drawn on its window now */
static void gw_strip_paint(GwSlot *s)
{
    RECT st;
    RECT cl;
    RECT wr;
    HDC dc;
    if (!gw_strip_at(s, &st, &cl) || !IsWindowVisible(s->hwnd) || !GetWindowRect(s->hwnd, &wr)) {
        return;
    }
    dc = GetWindowDC(s->hwnd);
    if (dc != NULL) {
        gw_strip_draw(s, dc, st.left - wr.left, st.top - wr.top, &st, &cl);
        ReleaseDC(s->hwnd, dc);
    }
}

/* NW-09b (the user's report of 2026-11-03: "'x' (close) icon stays no red higlighting"): the close button red only
 * while the pointer is over it. Set by WM_NCMOUSEMOVE on HTCLOSE (the leave tracked again at every move:
 * TrackMouseEvent TME_LEAVE | TME_NONCLIENT, which a capture or another tracking cancels without a leave message);
 * cleared by WM_NCMOUSEMOVE elsewhere on the frame, WM_NCMOUSELEAVE, WM_MOUSELEAVE, a move into the client, the end of a
 * press (released off it, or the capture lost) and the window hidden; and checked against the real pointer
 * (gw_close_hot_now) whenever the strip is drawn for another reason (activation, a move, the text, the theme), so a
 * lost leave can never keep it red. The glyph otherwise has the caption text's colour, the inactive one when inactive */
static int gw_close_hot_now(const GwSlot *s)
{
    POINT pt;
    RECT st;
    RECT cl;
    if (s == NULL || !s->compact || s->hwnd == NULL || !IsWindowVisible(s->hwnd) || !GetCursorPos(&pt) ||
        !gw_strip_at(s, &st, &cl) || !PtInRect(&cl, pt)) {
        return 0;
    }
    return WindowFromPoint(pt) == s->hwnd;
}

/* the hover state set (drawn when it changed) */
static void gw_close_hover(GwSlot *s, int hot)
{
    if (hot != s->close_hot) {
        s->close_hot = hot;
        gw_strip_paint(s);
    }
}

/* a stale hover dropped: the pointer is no longer over the button (no repaint: the caller draws) */
static void gw_close_check(GwSlot *s)
{
    if (s->close_hot && !s->close_down && !gw_close_hot_now(s)) {
        s->close_hot = 0;
    }
}

/* the strip's hit test at screen point pt (HTNOWHERE: not in the strip) */
static LRESULT gw_strip_hit(const GwSlot *s, POINT pt)
{
    RECT st;
    RECT cl;
    UINT dpi;
    int32_t edge;
    int32_t corner;
    if (!gw_strip_at(s, &st, &cl) || !PtInRect(&st, pt)) {
        return HTNOWHERE;
    }
    dpi = gw_dpi_of(s->hwnd);
    edge = MulDiv(GW_EDGE_PX, (int)dpi, 96);
    corner = gw_cap_px(dpi);
    if (s->sizable && pt.y < st.top + edge) {
        return pt.x < st.left + corner ? HTTOPLEFT : (pt.x >= st.right - corner ? HTTOPRIGHT : HTTOP);
    }
    if (PtInRect(&cl, pt)) {
        return HTCLOSE;
    }
    return HTCAPTION;
}

/* a right click on the strip: the Win16 window's system menu (one click on its system-menu box) */
static void gw_sysmenu_other(HWND h, const GwSlot *s);

static int gw_prepare(void)
{
    WNDCLASSEXW wc;
    if (g_gw_class) {
        return 0;
    }
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = gw_wndproc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    wc.hIcon = g_icon_big;
    wc.hIconSm = g_icon_small;
    wc.lpszClassName = GW_CLASS;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        g_gw_failure = HW_GW_FAIL_CLASS;
        return -1;
    }
    g_gw_class = 1;
    if (!g_gw_title_class) {           /* NW-09: the titles' (without it a caption keeps its own left-aligned text) */
        memset(&wc, 0, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = gw_title_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = GW_TITLE_CLASS;
        g_gw_title_class = RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }
    if (!g_gw_outline_class) {         /* NW-09e: the drag outline's (click-through, never activated, as the titles) */
        memset(&wc, 0, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = gw_title_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = GW_OUTLINE_CLASS;
        g_gw_outline_class = RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }
    return 0;
}

static void gw_fail(int why)
{
    g_gw_failure = why;
    g_gw_failed = 1;
    g_gw_stats.failures++;
    gw_retire_all();                   /* the stage shows everything at once; the subtype falls back at the boundary */
}

static void gw_text(GwSlot *s, const PNWinEntry *e)
{
    wchar_t w[128];
    int n;
    if (s->hwnd == NULL || strcmp(s->text, e->text) == 0) {
        return;
    }
    memcpy(s->text, e->text, sizeof s->text);
    n = MultiByteToWideChar(1252, 0, e->text, -1, w, 128);
    if (n <= 0) {
        w[0] = L'\0';
    }
    (void)SetWindowTextW(s->hwnd, w);  /* the window's own text stays the Win16 text (accessibility, the tests) */
    gw_title(s, 1);                    /* NW-09 */
}

/* a new host window for entry e in slot s (hidden): 0, or -1 */
static int gw_create(GwSlot *s, int index, const PNWinEntry *e)
{
    HWND h;
    memset(s, 0, sizeof *s);
    gw_style(e, &s->style, &s->exstyle);
    s->compact = gw_compact(e);        /* NW-09b */
    s->sizable = e->sizable;
    s->sysbox = (e->style & PNWIN_WS_SYSMENU) != 0u;
    s->look = e->look;                 /* NW-10 */
    memcpy(s->pens, e->pens, sizeof s->pens);
    if (g_gw_fail_next > 0 && --g_gw_fail_next == 0) {
        h = NULL;                      /* tests: this creation fails */
    } else {
        h = CreateWindowExW(s->exstyle, GW_CLASS, L"", s->style, 0, 0, 1, 1, g_hwnd, NULL, GetModuleHandleW(NULL),
                            NULL);
    }
    if (h == NULL) {
        memset(s, 0, sizeof *s);
        return -1;
    }
    s->hwnd = h;
    s->key.used = 1;
    s->key.kind = e->kind;
    s->key.chrome = e->chrome;
    s->key.h16 = e->h16;
    s->key.serial = e->serial;
    (void)SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)(index + 1));
    if (s->compact) {
        /* NW-09b: the strip as the frame's top (WM_NCCALCSIZE finds the slot only now) */
        (void)SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                                              SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    if (e->chrome == PNWIN_CHROME_CAPTION) {
        /* the title bar in the colour preference's mode, as the civ64 window's (NW-09: and Modern's chrome while the
           stage has it) */
        gw_chrome_window(h, gw_chrome_mode());
        gw_panel_chrome(h, s);         /* NW-10 */
        /* NW-08: the application's icons as the window's own (WM_GETICON: the task switcher and the like); NW-09: the
           caption itself draws no icon and its text centred (gw_title_make) */
        app_icons_load();
        (void)SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
        (void)SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);
        if (!s->compact) {
            gw_title_make(s);          /* NW-09b: a compact window's strip has its own title */
        }
    }
    g_gw_stats.created++;
    return 0;
}

/* the covered parts of entry e's body in the host client (view pixels from v) */
static void gw_cover_parts(GwSlot *s, const PNWinEntry *e, const PresentLayout *L)
{
    PresentRect fr[GW_COV_MAX];
    int n = pnwin_covered(e, fr, GW_COV_MAX);
    int i;
    s->ncov = 0;
    for (i = 0; i < n; i++) {
        PresentRect v;
        pnwin_view_cover(L, &fr[i], &v);
        (void)present_pop_view_rect(&v);       /* MODERN-47 */
        if (present_rect_empty(&v)) {
            continue;
        }
        s->cov[s->ncov].left = v.l - s->v.l;
        s->cov[s->ncov].top = v.t - s->v.t;
        s->cov[s->ncov].right = v.r - s->v.l;
        s->cov[s->ncov].bottom = v.b - s->v.t;
        s->ncov++;
    }
}

static int gw_stage_shows(void)
{
    return g_hwnd != NULL && IsWindowVisible(g_hwnd) && !IsIconic(g_hwnd);
}

/* the caption drawn active: the Win16 active window while the civ64 window is in front */
static void gw_activation(void)
{
    int i;
    HWND fg = GetForegroundWindow();
    int front = fg != NULL && (fg == g_hwnd || (g_game_menu_lent && fg == g_game_menu_wnd));   /* NW-14: its loop */
    for (i = 0; i < PNWIN_MAX; i++) {
        GwSlot *s = &g_gw[i];
        int want;
        if (!s->key.used || s->hwnd == NULL || s->key.chrome != PNWIN_CHROME_CAPTION) {
            continue;
        }
        want = front && ((s->key.h16 != 0u && s->key.h16 == g_gw_snap.active) ||
                         s->key.kind == PNWIN_KIND_PANEL);   /* NW-10: the page's panels with the page */
        if (want != s->active) {
            s->active = want;
            (void)SendMessageW(s->hwnd, WM_NCACTIVATE, (WPARAM)want, 0);
            gw_title(s, 0);            /* NW-09: the title's active or inactive colour */
        }
    }
}

/* the order of the shown host windows as w16's (the snapshot's, the topmost first), just above the stage */
static void gw_order(void)
{
    HWND want[PNWIN_MAX];
    const GwSlot *ws[PNWIN_MAX];
    int n = 0;
    int i;
    int j;
    for (i = 0; i < g_gw_snap.n; i++) {
        for (j = 0; j < PNWIN_MAX; j++) {
            const GwSlot *s = &g_gw[j];
            if (s->key.used && s->shown && s->key.kind == g_gw_snap.e[i].kind && s->key.h16 == g_gw_snap.e[i].h16 &&
                s->key.serial == g_gw_snap.e[i].serial) {
                ws[n] = s;
                want[n++] = s->hwnd;
                break;
            }
        }
    }
    if (n == g_gw_norder && memcmp(want, g_gw_order, (size_t)n * sizeof want[0]) == 0) {
        return;
    }
    {
        /* the window just above the group: from the stage upwards past the bridge's own windows */
        HWND above = g_hwnd;
        HWND prev;
        for (;;) {
            int ours = 0;
            above = GetWindow(above, GW_HWNDPREV);
            if (above == NULL) {
                break;
            }
            for (j = 0; j < n; j++) {
                ours |= want[j] == above || (ws[j]->title != NULL && ws[j]->title == above);   /* NW-09: its title */
            }
            if (!ours) {
                break;
            }
        }
        prev = above != NULL ? above : HWND_TOP;
        for (i = 0; i < n; i++) {
            (void)SetWindowPos(want[i], prev, 0, 0, 0, 0,
                               SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            gw_title_z(ws[i]);         /* NW-09: the title just above its window, below the windows above it */
            prev = want[i];
        }
    }
    memcpy(g_gw_order, want, (size_t)n * sizeof want[0]);
    g_gw_norder = n;
    g_gw_stats.orders++;
}

/* NW-14: the order made again after Windows changed it (the activation lent to the menu's host window raises it:
 * game_menu_track) */
static void gw_restack(void)
{
    g_gw_norder = 0;
    gw_order();
}

/* NW-08: the stage's place in the order changed (WM_WINDOWPOSCHANGED without SWP_NOZORDER): the host windows put back
 * just above it when Windows left the stage above them (the probe of 2026-11-03: the stage made topmost from outside,
 * as an "always on top" tool does, went above its own host windows, which then vanished behind the map) */
static void gw_stage_zchanged(void)
{
    if (!g_gw_on || g_gw_applying || g_gw_norder <= 0 || g_hwnd == NULL) {
        return;
    }
    if (GetWindow(g_hwnd, GW_HWNDPREV) != g_gw_order[g_gw_norder - 1]) {
        gw_restack();
    }
}

static int gw_maps(void);

/* NW-10: the panel slot `which` (PNWIN_PANEL_*), or NULL */
static const GwSlot *gw_panel_slot(uint32_t which)
{
    int i;
    for (i = 0; i < PNWIN_MAX; i++) {
        if (g_gw[i].key.used && g_gw[i].key.kind == PNWIN_KIND_PANEL && g_gw[i].key.serial == which) {
            return &g_gw[i];
        }
    }
    return NULL;
}

static int gw_panel_index(const GwSlot *s)
{
    return s->key.serial == PNWIN_PANEL_STATUS ? 1 : 0;
}

/* NW-10: the play area in the stage's client (client pixels): the page's map part (from the canvas's column 80 and row
 * 8, present.c panels_lay) within the client; the whole client without a layout */
static void gw_play_area(RECT *a)
{
    const PresentLayout *L = present_view_layout();
    SetRectEmpty(a);
    if (g_hwnd == NULL || !GetClientRect(g_hwnd, a) || L == NULL || L->w <= 0 || L->h <= 0) {
        return;
    }
    {
        LONG l = L->ox + (LONG)(((int64_t)PNWIN_PAGE_LEFT * L->sw + L->w - 1) / L->w);
        LONG t = L->oy + (LONG)(((int64_t)PNWIN_PAGE_TOP * L->sh + L->h - 1) / L->h);
        LONG r = L->ox + L->sw;
        LONG b = L->oy + L->sh;
        a->left = l > a->left ? l : a->left;
        a->top = t > a->top ? t : a->top;
        a->right = r < a->right ? r : a->right;
        a->bottom = b < a->bottom ? b : a->bottom;
        if (a->right <= a->left || a->bottom <= a->top) {
            (void)GetClientRect(g_hwnd, a);
        }
    }
}

/* NW-10: the screen point where panel slot s's client with view rectangle v starts: its remembered place from the
 * stage's client origin (a docked edge on the play area's edge), or, unset or off every monitor, the World Map's visible
 * frame at the stage's client corner and the status panel's right below it (the page's own order) */
static POINT gw_panel_origin(const GwSlot *s, const PresentRect *v)
{
    POINT o;
    POINT pt;
    RECT c;
    UINT dpi = gw_dpi_of(s->hwnd);
    LONG cap = s->compact ? gw_cap_px(dpi) + gw_ftop(s->style, s->exstyle, dpi) : 0;   /* FORUM-63: with the frame's top */
    LONG b = s->pborder > 0 ? s->pborder : MulDiv(1, (int)dpi, 96);
    LONG vw = v->r - v->l;
    LONG vh = v->b - v->t;
    const GwPanelPlace *pl = &g_gw_panel[gw_panel_index(s)];
    o.x = 0;
    o.y = 0;
    (void)ClientToScreen(g_hwnd, &o);
    gw_play_area(&c);
    if (pl->set) {
        RECT f;
        pt.x = o.x + pl->x;
        pt.y = o.y + pl->y;
        if (pl->dock_r) {
            pt.x = o.x + c.right - b - vw;
        }
        if (pl->dock_b) {
            pt.y = o.y + c.bottom - b - vh;
        }
        f.left = pt.x - b;
        f.top = pt.y - cap;
        f.right = pt.x + vw + b;
        f.bottom = pt.y + vh + b;
        if (MonitorFromRect(&f, MONITOR_DEFAULTTONULL) != NULL) {
            return pt;
        }
    }
    pt.x = o.x + c.left + b;
    pt.y = o.y + c.top + cap;
    if (gw_panel_index(s) == 1) {
        const GwSlot *m = gw_panel_slot(PNWIN_PANEL_MAP);
        if (m != NULL && m->shown && !present_rect_empty(&m->v)) {
            POINT mp = gw_panel_origin(m, &m->v);
            pt.x = mp.x;
            pt.y = mp.y + (m->v.b - m->v.t) + b + cap;
        }
    }
    return pt;
}

/* the outer rectangle (screen) of slot s's host window with its client over view rectangle v and xw view pixels more
 * (NW-09c), and the client's origin (pt): gw_place's, and NW-09e's outline of a move or size (gw_track) */
static void gw_outer(const GwSlot *s, const PresentRect *v, int32_t xw, RECT *out, POINT *origin)
{
    RECT r;
    POINT pt;
    UINT dpi;
    pt.x = v->l;
    pt.y = v->t;
    (void)ClientToScreen(g_hwnd, &pt);
    if (s->key.kind == PNWIN_KIND_PANEL) {
        pt = gw_panel_origin(s, v);    /* NW-10: the panel's own place, not the picture's */
    }
    r.left = pt.x;
    r.top = pt.y;
    r.right = pt.x + (v->r - v->l) + xw;   /* NW-09c: Status as wide as the World Map (gw_link_widths) */
    r.bottom = pt.y + (v->b - v->t);
    dpi = GetDpiForWindow(s->hwnd);
    if (dpi == 0u || !AdjustWindowRectExForDpi(&r, s->style, s->menu, s->exstyle, dpi)) {
        (void)AdjustWindowRectEx(&r, s->style, s->menu, s->exstyle);
    }
    if (s->compact) {
        r.top = pt.y - gw_cap_px(dpi);  /* NW-09b: the strip is the frame's top (WM_NCCALCSIZE) */
        r.top -= gw_ftop(s->style, s->exstyle, dpi);   /* FORUM-63: below the frame's own top before Windows 10 */
    }
    if (s->menu) {                     /* NW-14: the bar as Windows laid it out last (it wraps when narrow) */
        r.left += s->fix.left;
        r.top += s->fix.top;
        r.right += s->fix.right;
        r.bottom += s->fix.bottom;
    }
    {
        /* NW-08: while the stage is the map window, the frame's top kept on the stage's client, so that the native
         * caption (taller than Windows 3.1's) of a window at the screen's top does not cover the stage's menu bar: the
         * window moved down by that much (its client still shows its own view pixels, and its input maps through them) */
        LONG top = pt.y - v->t;
        if (s->key.kind != PNWIN_KIND_PANEL && gw_maps() && r.top < top) {
            LONG dy = top - r.top;
            r.top += dy;
            r.bottom += dy;
            pt.y += dy;
        }
    }
    *out = r;
    *origin = pt;
}

/* the host window at its place: the client over the view rectangle on the stage's screen place */
static void gw_place(GwSlot *s)
{
    RECT r;
    POINT pt;
    int show = s->shown && gw_stage_shows() && !g_gw_pause;   /* FORUM-63: hidden while the pause lasts */
    int moved = 0;
    if (s->hwnd == NULL) {
        return;
    }
    if (!show) {
        if (s->close_down && GetCapture() == s->hwnd) {
            (void)ReleaseCapture();    /* NW-09b: a press on the close button ends (WM_CAPTURECHANGED) */
        }
        s->close_hot = 0;
        if (IsWindowVisible(s->hwnd)) {
            (void)ShowWindow(s->hwnd, SW_HIDE);
        }
        gw_title(s, 0);                /* NW-09: hidden with it */
        return;
    }
    gw_outer(s, &s->v, s->xw, &r, &pt);
    if (!EqualRect(&r, &s->placed)) {
        (void)SetWindowPos(s->hwnd, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top,
                           SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        if (s->menu) {
            /* NW-14: AdjustWindowRectEx counts a bar of one row; the client measured, and the frame moved by what it
             * is off (the bar's height depends on the width only, so once is enough) */
            RECT c;
            POINT o;
            o.x = 0;
            o.y = 0;
            if (GetClientRect(s->hwnd, &c) && ClientToScreen(s->hwnd, &o)) {
                RECT d;
                d.left = pt.x - o.x;
                d.top = pt.y - o.y;
                d.right = pt.x + (s->v.r - s->v.l) + s->xw - (o.x + c.right);
                d.bottom = pt.y + (s->v.b - s->v.t) - (o.y + c.bottom);
                if (d.left != 0 || d.top != 0 || d.right != 0 || d.bottom != 0) {
                    r.left += d.left;
                    r.top += d.top;
                    r.right += d.right;
                    r.bottom += d.bottom;
                    s->fix.left += d.left;
                    s->fix.top += d.top;
                    s->fix.right += d.right;
                    s->fix.bottom += d.bottom;
                    (void)SetWindowPos(s->hwnd, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top,
                                       SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
                }
            }
        }
        s->placed = r;
        (void)InvalidateRect(s->hwnd, NULL, FALSE);
        g_gw_stats.placed++;
        moved = 1;
        if (s->key.kind == PNWIN_KIND_PANEL) {
            /* NW-10: the visible border as Windows made it (the default place puts the visible frame on the corner) */
            PresentRect e;
            POINT co;
            co.x = 0;
            co.y = 0;
            (void)ClientToScreen(s->hwnd, &co);
            gw_ext(s->hwnd, &e);
            if (co.x - e.l > 0 && co.x - e.l < 32 && co.x - e.l != s->pborder) {
                s->pborder = co.x - e.l;
                gw_place(s);           /* once more at the measured border (it does not change again) */
                return;
            }
        }
    }
    if (!IsWindowVisible(s->hwnd) && !present_picture_held()) {   /* MODERN-26: shown with the view it shows */
        (void)ShowWindow(s->hwnd, SW_SHOWNA);
        moved = 1;
    }
    if (moved || (s->title != NULL && !IsWindowVisible(s->title))) {
        gw_title(s, 0);                /* NW-09: the centred title follows the caption */
    }
}

/* NW-09c (docs/native-windows-record.md 15, "The Status width"): the Status window's host window as wide as the World
 * Map's. The core's Status window is 0xA0 + 2 x cxFrame wide when opened (a 160-pixel client, as the World Map's), but
 * its track limit is one frame narrower (WdwStatusProc 1218:0049..00E1, 1218:05D6), so any move or size of it through
 * the Win16 loop makes its client 157 pixels; the World Map's limit (1210:04B6, 0xA1 + cxFrame) keeps its 160. That is
 * the original's behaviour and stays in the core (its layout, civ.prf and logs unchanged): only the host window grows.
 * While both are shown, the Status host window's client gets xw view pixels more than its view rectangle, the World
 * Map's client width less its own (never less than 0: a World Map sized narrower than the Status panel leaves Status
 * at its own width; the panel is never cut). The host window keeps its left edge on the Win16 window's (so that the
 * first move, where the core narrows the window, does not shift it: a snapped edge stays where it snapped) and grows
 * to the right; the panel is drawn xl = xw / 2 pixels into it and the rest right of it, so that its margins stay even
 * (the panel's place on the screen up to xl pixels right of the core's; the client's mapping follows). They are drawn
 * as the panel's first and last columns repeated (gw_extra; the panel's outer margin in every profile), and the pointer
 * there is the panel's first or last column (gw_view_x). Linked: a size or move of either window, a profile or DPI change
 * places it again at the next sync. Identified by the core's class names (WdwSmMapOpen 1210:025B, WdwStatusOpen
 * 1218:0386) */
/* the World Map's and the Status window's entries of snapshot snap (the first of each class), or -1 */
static void gw_link_pair(const PNWinSnap *snap, int *im, int *is)
{
    int i;
    *im = -1;
    *is = -1;
    for (i = 0; i < snap->n; i++) {
        const PNWinEntry *e = &snap->e[i];
        if (e->kind != PNWIN_KIND_WINDOW) {
            continue;
        }
        if (strcmp(e->cls, "WdwSmMap") == 0 && *im < 0) {
            *im = i;
        } else if (strcmp(e->cls, "WdwStatus") == 0 && *is < 0) {
            *is = i;
        }
    }
}

/* the Status host window's added width with the World Map's view rectangle vm and its own vs */
static int32_t gw_link_xw(const PresentRect *vm, const PresentRect *vs)
{
    if (!present_rect_empty(vm) && !present_rect_empty(vs) && (vm->r - vm->l) > (vs->r - vs->l)) {
        return (vm->r - vm->l) - (vs->r - vs->l);
    }
    return 0;
}

static void gw_link_widths(const PNWinSnap *snap, const int *slot_of, const PresentLayout *L)
{
    int im;
    int is;
    int i;
    gw_link_pair(snap, &im, &is);
    for (i = 0; i < PNWIN_MAX; i++) {
        int32_t xw = 0;
        GwSlot *s = &g_gw[i];
        if (is >= 0 && slot_of[is] == i && im >= 0 && L != NULL && snap->e[is].shown && snap->e[im].shown) {
            PresentRect vm;
            PresentRect vs;
            pnwin_view_rect(L, &snap->e[im].body, &vm);
            pnwin_view_rect(L, &snap->e[is].body, &vs);
            (void)present_pop_view_rect(&vm);  /* MODERN-47 */
            (void)present_pop_view_rect(&vs);
            xw = gw_link_xw(&vm, &vs);
        }
        if (xw != s->xw) {
            s->xw = xw;
            s->xl = xw / 2;
            if (s->hwnd != NULL) {
                (void)InvalidateRect(s->hwnd, NULL, FALSE);
            }
        }
    }
}

/* NW-09c: a client x of slot s as a view x: in the added width beside the panel its first or last column */
static int32_t gw_view_x(const GwSlot *s, int32_t cx)
{
    int32_t w = s->v.r - s->v.l;
    cx -= s->xl;
    if (s->xw > 0 && w > 0) {
        cx = cx < 0 ? 0 : (cx >= w ? w - 1 : cx);
    }
    return s->v.l + cx;
}

/* NW-09c: client rows [top, bottom) of slot s's added width: the panel's first column repeated left of it, its last
 * column right of it */
static void gw_extra(HDC dc, const GwSlot *s, int32_t top, int32_t bottom)
{
    int32_t w = s->v.r - s->v.l;
    int32_t h = s->v.b - s->v.t;
    int32_t xr = s->xw - s->xl;
    if (s->xw <= 0 || w <= 0) {
        return;
    }
    top = top < 0 ? 0 : top;
    bottom = bottom > h ? h : bottom;
    if (top >= bottom) {
        return;
    }
    if (g_memdc == NULL || g_bits == NULL) {
        RECT r;
        r.top = top;
        r.bottom = bottom;
        r.left = 0;
        r.right = s->xl;
        (void)FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        r.left = s->xl + w;
        r.right = s->xl + w + xr;
        (void)FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        return;
    }
    (void)SetStretchBltMode(dc, COLORONCOLOR);
    if (s->xl > 0) {
        (void)StretchBlt(dc, 0, top, s->xl, bottom - top, g_memdc, s->v.l, s->v.t + top, 1, bottom - top, SRCCOPY);
    }
    if (xr > 0) {
        (void)StretchBlt(dc, s->xl + w, top, xr, bottom - top, g_memdc, s->v.r - 1, s->v.t + top, 1, bottom - top,
                         SRCCOPY);
    }
}

/* NW-09d (the user's report of 2026-11-03: "Status and world map windows cover more than their visible areas, this is
 * especially prominent when 1:1 is not selected"; docs/native-windows-record.md 15): the Win16 frame and caption are
 * scaled with the picture (23 Win16 rows above the body: 69 pixels at 3:1), the host window's own are not (the strip
 * 19 pixels and a 1-pixel border at 96 DPI), so the stage showed the rest of the Win16 frame around each host window
 * (as NW-08's bands) and a click there went to that frame. Now w16 treats such a window as frameless
 * (w16_native_frameless_fn, asked at the game's PeekMessage): only its body hides the windows below and takes the
 * mouse, its frame and caption rows show and give the map beneath; the stage draws no bands for it (its cover is its
 * body). A host window with a frame of its own (any chrome but none), shown, is frameless */
static int gw_frameless(uint16_t h16)
{
    int i;
    if (!g_gw_on || (g_gw_admit != PNWIN_ADMITTED && !g_gw_pause)) {
        return 0;
    }
    for (i = 0; i < PNWIN_MAX; i++) {
        const GwSlot *s = &g_gw[i];
        if (s->key.used && s->key.kind == PNWIN_KIND_WINDOW && s->key.h16 == h16) {
            /* MODERN-26: one placed but not shown while present holds the window's picture counts as shown: the core
             * draws it frameless already, so that the view shown at the hold's end is the final one.
             * FORUM-63: so does one hidden by the pause (it is shown again as it was) */
            return s->key.chrome != PNWIN_CHROME_NONE && s->shown && s->hwnd != NULL &&
                   (IsWindowVisible(s->hwnd) || g_gw_pause || (present_picture_held() && gw_stage_shows()));
        }
    }
    return 0;
}

/* NW-09d: the bridge's own press on Win16 frame part `part` of slot s (n mouse messages at its point) reaches the
 * frame, although the window is frameless for the stage's clicks */
static void gw_part_token(const GwSlot *s, int part, int n)
{
    w16_native_part_token(s->key.h16, s->ax[part], s->ay[part], n);
}

/* NW-09d: screen point pt lies outside host window h's visible frame (DWM's bounds: the invisible sizing border) */
static int gw_outside(HWND h, POINT pt)
{
    PresentRect e;
    gw_ext(h, &e);
    return pt.x < e.l || pt.x >= e.r || pt.y < e.t || pt.y >= e.b;
}

/* NW-09d: a sizable compact window's sizing edges inside its visible frame (pt in it): GW_EDGE_PX at the sides and the
 * bottom (the border and the client's edge columns), the corners as long as the strip is high; the strip's top rows
 * are gw_strip_hit's. HTNOWHERE elsewhere or when not sizable */
static LRESULT gw_edge_hit(HWND h, const GwSlot *s, POINT pt)
{
    PresentRect e;
    UINT dpi;
    int32_t edge;
    int32_t corner;
    if (!s->sizable) {
        return HTNOWHERE;
    }
    gw_ext(h, &e);
    dpi = gw_dpi_of(h);
    edge = MulDiv(GW_EDGE_PX, (int)dpi, 96);
    corner = gw_cap_px(dpi);
    if (pt.y >= e.b - edge) {
        return pt.x < e.l + corner ? HTBOTTOMLEFT : (pt.x >= e.r - corner ? HTBOTTOMRIGHT : HTBOTTOM);
    }
    if (pt.x < e.l + edge) {
        return pt.y >= e.b - corner ? HTBOTTOMLEFT : HTLEFT;
    }
    if (pt.x >= e.r - edge) {
        return pt.y >= e.b - corner ? HTBOTTOMRIGHT : HTRIGHT;
    }
    return HTNOWHERE;
}

/* NW-09e (the user's report of 2026-11-03: "These two screenshot from integer scale selected game in the latest build
 * demonstrates actual window vs its frame discrepancy when player wants to drag & drop them"; docs/native-windows-record.md
 * 15): w16's move/size outline is the Win16 window's rectangle, its frame and caption scaled with the picture, so above
 * 1:1 it stood well outside the host window the player drags. For a frameless window w16 draws none and tells
 * gw_track instead; the outline here is the host window's visible frame (DWM's bounds) as gw_place will put it when the
 * Win16 window takes the outline's rectangle: the body the same insets inside it, its view rectangle, gw_outer, the
 * visible frame's insets in the window rectangle now. So the release puts the window exactly on the outline (and the
 * magnetic edges, which correct the pointer before w16's loop, move the outline onto the edge too). Drawn as w16's
 * band: three Win16 pixels wide at the view scale, every other cell (a Win16 pixel) black and white, on a layered,
 * click-through window above the game windows. */
static void gw_outline_hide(void)
{
    if (g_gw_outline != NULL && IsWindowVisible(g_gw_outline)) {
        (void)ShowWindow(g_gw_outline, SW_HIDE);
    }
    SetRectEmpty(&g_gw_outline_r);
}

static void gw_outline_show(const RECT *r, int32_t bw)
{
    int32_t w = r->right - r->left;
    int32_t h = r->bottom - r->top;
    int32_t cell = bw / 3 < 1 ? 1 : bw / 3;
    HWND z;
    if (w <= 0 || h <= 0 || g_hwnd == NULL || !g_gw_outline_class) {
        gw_outline_hide();
        return;
    }
    if (g_gw_outline == NULL) {
        g_gw_outline = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                       GW_OUTLINE_CLASS, L"", WS_POPUP, 0, 0, 1, 1, g_hwnd, NULL,
                                       GetModuleHandleW(NULL), NULL);
        if (g_gw_outline == NULL) {
            return;
        }
    }
    if (!EqualRect(r, &g_gw_outline_r)) {
        BITMAPINFO bi;
        void *bits = NULL;
        HDC sdc = GetDC(NULL);
        HDC mdc = CreateCompatibleDC(sdc);
        HBITMAP bm;
        memset(&bi, 0, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        bm = mdc != NULL ? CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
        if (bm != NULL && bits != NULL) {
            uint32_t *px = (uint32_t *)bits;
            HGDIOBJ old = SelectObject(mdc, bm);
            POINT dst;
            POINT src;
            SIZE size;
            BLENDFUNCTION bf;
            int32_t y;
            memset(px, 0, (size_t)w * (size_t)h * 4u);   /* transparent inside */
            for (y = 0; y < h; y++) {
                int32_t x;
                int row = y < bw || y >= h - bw;
                for (x = 0; x < w; x++) {
                    if (!row && x >= bw && x < w - bw) {
                        x = w - bw - 1;        /* skip the inside */
                        continue;
                    }
                    px[(size_t)y * (size_t)w + (size_t)x] = ((x / cell + y / cell) & 1) ? 0xFF000000u : 0xFFFFFFFFu;
                }
            }
            dst.x = r->left;
            dst.y = r->top;
            src.x = 0;
            src.y = 0;
            size.cx = w;
            size.cy = h;
            bf.BlendOp = AC_SRC_OVER;
            bf.BlendFlags = 0;
            bf.SourceConstantAlpha = 255;
            bf.AlphaFormat = AC_SRC_ALPHA;
            if (UpdateLayeredWindow(g_gw_outline, sdc, &dst, &size, mdc, &src, 0, &bf, ULW_ALPHA)) {
                g_gw_outline_r = *r;
                g_gw_outline_draws++;
            }
            (void)SelectObject(mdc, old);
        }
        if (bm != NULL) {
            (void)DeleteObject(bm);
        }
        if (mdc != NULL) {
            (void)DeleteDC(mdc);
        }
        (void)ReleaseDC(NULL, sdc);
    }
    z = (GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0 ? HWND_TOPMOST : HWND_TOP;
    (void)SetWindowPos(g_gw_outline, z, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER |
                                                    SWP_SHOWWINDOW);
}

/* w16_native_track_fn: Win16 window h16's loop outline at cur (r0 its rectangle at the start), or none (on 0) */
static void gw_track(uint16_t h16, int on, const int16_t r0[4], const int16_t cur[4])
{
    const PresentLayout *L = present_view_layout();
    const PNWinEntry *e = NULL;
    const GwSlot *s = NULL;
    PresentRect b;
    PresentRect v;
    PresentRect ext;
    RECT outer;
    RECT now;
    POINT o;
    int32_t bw;
    int32_t xw = 0;
    int i;
    (void)r0;                         /* the insets are the snapshot's (the same window rectangle) */
    if (!on || L == NULL || !g_gw_on || !g_gw_have_snap) {
        gw_outline_hide();
        return;
    }
    for (i = 0; i < PNWIN_MAX; i++) {
        if (g_gw[i].key.used && g_gw[i].key.kind == PNWIN_KIND_WINDOW && g_gw[i].key.h16 == h16 &&
            g_gw[i].hwnd != NULL && g_gw[i].shown) {
            s = &g_gw[i];
        }
    }
    for (i = 0; i < g_gw_snap.n; i++) {
        if (g_gw_snap.e[i].kind == PNWIN_KIND_WINDOW && g_gw_snap.e[i].h16 == h16) {
            e = &g_gw_snap.e[i];
        }
    }
    if (s == NULL || e == NULL) {
        gw_outline_hide();
        return;
    }
    b.l = cur[0] + (e->body.l - e->wr.l);
    b.t = cur[1] + (e->body.t - e->wr.t);
    b.r = cur[2] - (e->wr.r - e->body.r);
    b.b = cur[3] - (e->wr.b - e->body.b);
    pnwin_view_rect(L, &b, &v);
    if (present_rect_empty(&v)) {
        gw_outline_hide();             /* off the picture: no host window would show either */
        return;
    }
    {
        /* NW-09c: the Status window's added width as gw_link_widths will make it at that place (it grows when the
         * window's view is cut at the picture's edge: the probe of 2026-11-03, Status dragged past the left edge) */
        int im;
        int is;
        gw_link_pair(&g_gw_snap, &im, &is);
        if (im >= 0 && is >= 0 && &g_gw_snap.e[is] == e && e->shown && g_gw_snap.e[im].shown) {
            PresentRect vm;
            pnwin_view_rect(L, &g_gw_snap.e[im].body, &vm);
            xw = gw_link_xw(&vm, &v);
        }
    }
    gw_outer(s, &v, xw, &outer, &o);
    gw_ext(s->hwnd, &ext);
    now.left = outer.left + (ext.l - s->placed.left);
    now.top = outer.top + (ext.t - s->placed.top);
    now.right = outer.right + (ext.r - s->placed.right);
    now.bottom = outer.bottom + (ext.b - s->placed.bottom);
    bw = L->policy == PRESENT_INTEGER ? 3 * L->kx : (L->w > 0 ? (int32_t)MulDiv(3, L->sw, L->w) : 3);
    gw_outline_show(&now, bw < 1 ? 1 : bw);
}

/* NW-08: the game's map window taken out of snapshot s (pnwin_main): kept as the stage's (g_gw_main), and the windows
 * below it are behind it (the stage is below every host window; w16 fills the screen with the map's client). 1 when
 * the map window changed (another or none) */
static int gw_take_main(PNWinSnap *s)
{
    GwMain was = g_gw_main;
    int m = pnwin_main(s);
    int i;
    memset(&g_gw_main, 0, sizeof g_gw_main);
    if (m >= 0) {
        g_gw_main.on = 1;
        g_gw_main.h16 = s->e[m].h16;
        g_gw_main.serial = s->e[m].serial;
        memmove(&s->e[m], &s->e[m + 1], (size_t)(s->n - m - 1) * sizeof s->e[0]);
        s->n--;
        for (i = m; i < s->n; i++) {
            if (s->e[i].kind == PNWIN_KIND_WINDOW) {
                s->e[i].shown = 0;
            }
        }
    }
    return was.on != g_gw_main.on || was.h16 != g_gw_main.h16 || was.serial != g_gw_main.serial;
}

/* NW-10: panel slot s's pixels drawn again at its view rectangle (present_panel_render, the stage's layout and filter)
 * into its own DIB, and shown */
static void gw_panel_render(GwSlot *s)
{
    int32_t w = s->v.r - s->v.l;
    int32_t h = s->v.b - s->v.t;
    s->pdirty = 0;
    if (s->hwnd == NULL || w <= 0 || h <= 0) {
        return;
    }
    if (s->pdc == NULL || s->pw != w || s->ph != h) {
        BITMAPINFO bi;
        void *bits = NULL;
        gw_panel_free(s);
        memset(&bi, 0, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        s->pdc = CreateCompatibleDC(NULL);
        s->pbm = s->pdc != NULL ? CreateDIBSection(s->pdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
        if (s->pbm == NULL || bits == NULL) {
            gw_panel_free(s);
            return;
        }
        s->pold = SelectObject(s->pdc, s->pbm);
        s->pbits = (uint32_t *)bits;
        s->pw = w;
        s->ph = h;
    }
    if (!present_panel_render(gw_panel_index(s), &s->v, s->pbits)) {
        memset(s->pbits, 0, (size_t)w * (size_t)h * sizeof *s->pbits);
    }
    (void)GdiFlush();
    g_gw_prenders++;
    if (IsWindowVisible(s->hwnd)) {
        HDC dc = GetDC(s->hwnd);
        if (dc != NULL) {
            (void)BitBlt(dc, 0, 0, w, h, s->pdc, 0, 0, SRCCOPY);
            ReleaseDC(s->hwnd, dc);
        }
    }
}

/* NW-10: the panels whose pixels are due (force: all) drawn again */
static void gw_panels_render(int force)
{
    int i;
    for (i = 0; i < PNWIN_MAX; i++) {
        GwSlot *s = &g_gw[i];
        if (s->key.used && s->key.kind == PNWIN_KIND_PANEL && s->shown && (force || s->pdirty)) {
            gw_panel_render(s);
        }
    }
}

/* NW-10: at every show of the picture (host_show, after gw_sync): the page's column (rows 8..200 of the frame's first
 * 80 columns, which the stage does not show) compared with the panels' last render; changed, the panels drawn again */
static void gw_panels_follow(const uint32_t *logical, int32_t w, int32_t h)
{
    int changed = 0;
    int32_t y;
    if (!g_gw_on || !g_gw_panels || logical == NULL || w < PNWIN_PAGE_LEFT || h < 200) {
        g_gw_pcache_ok = 0;
        return;
    }
    for (y = PNWIN_PAGE_TOP; y < 200; y++) {
        const uint32_t *row = logical + (size_t)y * (size_t)w;
        uint32_t *c = g_gw_pcache + (size_t)y * PNWIN_PAGE_LEFT;
        if (!g_gw_pcache_ok || memcmp(c, row, PNWIN_PAGE_LEFT * sizeof *row) != 0) {
            memcpy(c, row, PNWIN_PAGE_LEFT * sizeof *row);
            changed = 1;
        }
    }
    g_gw_pcache_ok = 1;
    gw_panels_render(changed);
}

/* one snapshot applied: the plan, then the destroyed, the made (rolled back together on a failure), the updates, the
 * order. 0, or -1 (failed: everything retired, the fallback waits for the boundary). NW-08: a new snapshot is kept
 * (g_gw_snap) without the map window first (gw_take_main) */
static int gw_apply(const PNWinSnap *snap)
{
    PNWinKey keys[PNWIN_MAX];
    PNWinPlan plan;
    int made[PNWIN_MAX];
    int nmade = 0;
    int slot_of[PNWIN_MAX];
    const PresentLayout *L = present_view_layout();
    int stage_dirty = 0;
    int held = present_picture_held();         /* MODERN-26 */
    int i;
    int j;
    if (snap != &g_gw_snap) {
        g_gw_snap = *snap;
        stage_dirty = gw_take_main(&g_gw_snap);
        snap = &g_gw_snap;
    }
    if (snap->overflow) {
        gw_fail(HW_GW_FAIL_OVERFLOW);
        return -1;
    }
    for (j = 0; j < PNWIN_MAX; j++) {
        keys[j] = g_gw[j].key;
    }
    if (pnwin_plan(keys, PNWIN_MAX, snap, &plan) != 0) {
        gw_fail(HW_GW_FAIL_OVERFLOW);
        return -1;
    }
    for (i = 0; i < plan.ndestroy; i++) {      /* the old identities first */
        gw_destroy_slot(&g_gw[plan.destroy[i]]);
        stage_dirty = 1;
    }
    memcpy(slot_of, plan.slot_of, sizeof slot_of);
    for (i = 0; i < plan.ncreate; i++) {
        int e = plan.create[i];
        j = 0;
        while (j < PNWIN_MAX && g_gw[j].key.used) {
            j++;
        }
        if (j == PNWIN_MAX || gw_create(&g_gw[j], j, &snap->e[e]) != 0) {
            int k;
            for (k = 0; k < nmade; k++) {      /* this sync's candidates go; the slots before it stay ... */
                gw_destroy_slot(&g_gw[made[k]]);
            }
            gw_fail(HW_GW_FAIL_CREATE);        /* ... until the fallback retires them all */
            return -1;
        }
        made[nmade++] = j;
        slot_of[e] = j;
    }
    g_gw_have_snap = 1;
    gw_link_widths(snap, slot_of, L);  /* NW-09c: before any placing (no intermediate width) */
    for (i = 0; i < snap->n; i++) {
        const PNWinEntry *e = &snap->e[i];
        GwSlot *s = &g_gw[slot_of[i]];
        PresentRect v;
        PresentRect cover;
        int shown;
        if (held && s->hwnd != NULL && IsWindowVisible(s->hwnd) && s->shown) {
            /* MODERN-26: the window keeps its picture (present's layout hold, or the whole view after it not shown
             * yet): a shown host window keeps its place and its pixels, the held picture's, until it is shown */
            s->z = i;
            continue;
        }
        memset(&v, 0, sizeof v);
        memset(&cover, 0, sizeof cover);
        if (L != NULL && e->kind == PNWIN_KIND_PANEL) {
            pnwin_panel_view(L, &e->body, &v);   /* NW-10: the column's pixels, left of and above the client */
            s->pn = present_tool_panel_n();      /* MODERN-56: "Draw World Map and Status Windows at" */
            if (s->pn > 1 && !present_rect_empty(&v)) {
                v.r = v.l + s->pn * (v.r - v.l);
                v.b = v.t + s->pn * (v.b - v.t);
            }
        } else if (L != NULL) {
            pnwin_view_rect(L, &e->body, &v);
            (void)present_pop_view_rect(&v);   /* MODERN-47: a magnified popup's body where it is shown */
            if (e->kind == PNWIN_KIND_WINDOW) {
                pnwin_view_cover(L, &e->wr, &cover);
                (void)present_pop_view_rect(&cover);
                if (w16_native_frameless(e->h16)) {
                    cover = v;         /* NW-09d: its frame shows the windows below: no bands */
                }
            }
        }
        shown = e->shown && !present_rect_empty(&v);
        s->has_menu = e->has_menu;
        s->z = i;
        s->parts = e->parts;
        memcpy(s->ax, e->ax, sizeof s->ax);
        memcpy(s->ay, e->ay, sizeof s->ay);
        if (s->hwnd != NULL) {
            DWORD st;
            DWORD ex;
            int compact = gw_compact(e);
            int sysbox = (e->style & PNWIN_WS_SYSMENU) != 0u;
            gw_style(e, &st, &ex);
            s->sizable = e->sizable;
            if (st != s->style || ex != s->exstyle || compact != s->compact) {   /* 05: buttons or the sizing frame
                                                           changed (maximized, restored); NW-09b: the strip: in place */
                s->style = st;
                (void)SetWindowLongPtrW(s->hwnd, GWL_STYLE, (LONG_PTR)(st | (IsWindowVisible(s->hwnd) ? WS_VISIBLE : 0u)));
                if (ex != s->exstyle) {
                    s->exstyle = ex;
                    (void)SetWindowLongPtrW(s->hwnd, GWL_EXSTYLE, (LONG_PTR)ex);
                }
                if (compact != s->compact) {
                    s->compact = compact;
                    s->close_hot = 0;
                    s->close_down = 0;
                    if (compact && s->title != NULL) {
                        (void)DestroyWindow(s->title);   /* the strip draws the title now */
                        s->title = NULL;
                        s->text_hidden = 0;
                    }
                }
                s->sysbox = sysbox;
                (void)SetWindowPos(s->hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                                                          SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
                if (!s->compact && s->title == NULL && e->chrome == PNWIN_CHROME_CAPTION) {
                    gw_title_make(s);
                }
                memset(&s->placed, 0, sizeof s->placed);
                gw_title(s, 1);
            } else if (sysbox != s->sysbox) {
                s->sysbox = sysbox;
                gw_title(s, 1);        /* the strip's close button comes or goes */
            }
        }
        if (e->chrome == PNWIN_CHROME_CAPTION) {
            gw_text(s, e);
        }
        if (shown != s->shown || !rect_eq(&cover, &s->cover)) {
            stage_dirty = 1;
        }
        s->shown = shown;
        s->cover = cover;
        if (!shown) {
            memset(&s->cover, 0, sizeof s->cover);
        }
        if (!rect_eq(&v, &s->v)) {
            s->v = v;
            s->pdirty = 1;             /* NW-10: a panel's pixels drawn again at its new view rectangle */
            if (s->hwnd != NULL) {
                (void)InvalidateRect(s->hwnd, NULL, FALSE);
            }
        }
        if (e->kind == PNWIN_KIND_PANEL &&
            (e->look != s->look || memcmp(e->pens, s->pens, sizeof s->pens) != 0)) {
            s->look = e->look;         /* NW-10: the page's palette changed (or the profile): the strip and frame */
            memcpy(s->pens, e->pens, sizeof s->pens);
            if (s->hwnd != NULL) {
                gw_panel_chrome(s->hwnd, s);
                gw_strip_paint(s);
            }
        }
        if (L != NULL) {
            int old = s->ncov;
            RECT before[GW_COV_MAX];
            memcpy(before, s->cov, sizeof before);
            gw_cover_parts(s, e, L);
            if ((old != s->ncov || memcmp(before, s->cov, (size_t)s->ncov * sizeof before[0]) != 0) &&
                s->hwnd != NULL) {
                (void)InvalidateRect(s->hwnd, NULL, FALSE);
            }
        }
        gw_place(s);
    }
    gw_panels_render(0);               /* NW-10: the panels at a new view rectangle */
    gw_order();
    gw_activation();
    if (stage_dirty && g_hwnd != NULL) {
        (void)InvalidateRect(g_hwnd, NULL, FALSE);
        for (j = 0; j < PNWIN_MAX; j++) {      /* NW-08: and the host clients under the bands that moved */
            if (g_gw[j].key.used && g_gw[j].shown && g_gw[j].hwnd != NULL) {
                (void)InvalidateRect(g_gw[j].hwnd, NULL, FALSE);
            }
        }
    }
    g_gw_stats.syncs++;
    return 0;
}

/* the scene's admission now and what goes with it (gw_sync's first part; MODERN-26: also host_layout_pending's) */
static int gw_admit_now(void)
{
    int why = pnwin_admit();
    if (why != g_gw_admit) {
        gw_trace("admit", (uint32_t)why, (uint32_t)g_gw_admit,
                 why == PNWIN_ADMITTED ? "admitted" : pnwin_why_text(why));   /* MODERN-18 */
        g_gw_admit = why;
        g_gw_stats.admission_changes++;
    }
    {
        /* NW-10: the Amiga and Atari ST play page shows its panels as host windows; its Win16 windows keep their
           own geometry (the page draws its map, not the core's map window) */
        int prof = present_profile_visible();
        int panels = why == PNWIN_ADMITTED && (prof == PRESENT_PROFILE_AMIGA || prof == PRESENT_PROFILE_ATARI_ST);
        int core = why == PNWIN_ADMITTED && !panels;
        if (panels != g_gw_panels && g_gw_have_snap) {
            gw_retire_all();           /* the other kind of snapshot: the host windows of the one before go */
        }
        g_gw_panels = panels;
        /* NW-08: the map window fills the screen while shown. MODERN-49 (the user's report of 2026-11-12: the Amiga
           and Atari ST map could not be moved north or south in a maximized window): with the panels too, so that
           the game's view covers the client as the page's map part does (as with DOS); in its Win16 rectangle
           (660 x 456) most of the page's squares lay outside it and their clicks went to the game's own World Map,
           which shows only the rows near its view. Kept while the page's own screens or a popup over it take the
           panels away (FRAME): taking the fill away there moved the map window back in the middle of the game's
           popup (a click on a square with units: its list), which then took no more input */
        if (panels) {
            g_gw_pfill = 1;
        } else if ((prof != PRESENT_PROFILE_AMIGA && prof != PRESENT_PROFILE_ATARI_ST) || why != PNWIN_WHY_FRAME) {
            g_gw_pfill = 0;
        }
        {
            /* FORUM-63 (N2; docs/forum-63-record.md; a tester's report on v1.3: "when I exit a city window in DOS mode
               everything moves jarringly and flashes"): the DOS and SNES graphics show the city, the Civilopedia and
               the reports as full screens of their own (FRAME). Until now that retired the whole native layout: the
               map window back in its Win16 rectangle, the stage's scroll bars and menu bar gone (the stage's client
               and with it the game's screen another size), the Win16 frames drawn again; and leaving the screen
               built it all again over several shows (the framed map, the bars, the menu, the fill, the frameless
               windows), each one visible. Now such a screen over a game whose map window the stage is only pauses
               the windows: the host windows are hidden (kept, gw_place), everything else stays as it is, so nothing
               is laid out again when the screen ends: the host windows are shown at the same places. It ends with
               the map window (a new game, the title) or another kind of graphics, as before. */
            int pause = g_gw_have_snap &&
                        pnwin_pause(why, prof == PRESENT_PROFILE_DOS || prof == PRESENT_PROFILE_SNES,
                                    g_gw_main.on ? g_gw_main.h16 : (uint16_t)0u, w16_native_map());
            if (pause != g_gw_pause) {
                gw_trace("pause", (uint32_t)pause, (uint32_t)why,
                         pause ? "a full screen of the graphics over the game: the host windows wait (FORUM-63)"
                               : "the pause ends (FORUM-63)");
                g_gw_pause = pause;
                if (g_hwnd != NULL) {
                    (void)InvalidateRect(g_hwnd, NULL, FALSE);
                }
            }
        }
        w16_native_map_want(core || g_gw_pfill || g_gw_pause);
        w16_native_frameless_fn = core || g_gw_pause ? gw_frameless : NULL;   /* NW-09d */
        w16_native_track_fn = core ? gw_track : NULL;          /* NW-09e */
    }
    return why;
}

/* at every show of the picture (host_show): the host windows follow the Win16 windows now; outside the guard (a new
 * view: the stage resized) the last snapshot is placed again */
static void gw_sync(void)
{
    int why;
    if (!g_gw_on || g_hwnd == NULL || g_gw_applying) {
        return;
    }
    g_gw_applying = 1;
    gw_trace_open();                   /* MODERN-18 */
    why = gw_admit_now();
    if (g_gw_pause) {
        int i;                         /* FORUM-63: the host windows hidden, kept as they are */
        for (i = 0; i < PNWIN_MAX; i++) {
            if (g_gw[i].key.used) {
                gw_place(&g_gw[i]);
            }
        }
        gw_outline_hide();
    } else if (why != PNWIN_ADMITTED) {
        gw_retire_all();
    } else if (g_gw_panels) {
        static PNWinSnap psnap;
        if (pnwin_panels(&psnap) == 0) {
            (void)gw_apply(&psnap);
        } else if (g_gw_have_snap) {
            (void)gw_apply(&g_gw_snap);
        }
    } else {
        static PNWinSnap snap;
        if (pnwin_read(&snap) == 0) {
            (void)gw_apply(&snap);
        } else if (g_gw_have_snap) {
            (void)gw_apply(&g_gw_snap);
        }
    }
    g_gw_applying = 0;
}

/* MODERN-26 (host.h): the layout hold's question. The native windows' admission and the map window's want as the next
 * show's gw_sync would set them (so that the map window fills the screen at the game's next PeekMessage, not only after
 * a show of the layout before), then w16's answer. MODERN-35: then the stage's own parts: the native scroll bars the
 * stage shows as the map window and the native menu bar, as the pump's next step gives them (gw_bars_sync,
 * game_menu_sync), take the client from the screen the game has followed. Before them w16 is done (the map filled, the
 * screen of the stage's client then) and the hold ended there: the game's framed layout shown, then small in the
 * middle when the bars came, then again when the menu came (the user's video of 2026-11-07) */
int host_layout_pending(int32_t fw, int32_t fh)
{
    if (g_gw_on && g_hwnd != NULL && !g_gw_applying) {
        g_gw_applying = 1;
        gw_trace_open();
        (void)gw_admit_now();
        g_gw_applying = 0;
    }
    if (w16_layout_pending(fw, fh)) {
        return 1;
    }
    return g_hwnd != NULL && (gw_maps() != g_gw_bars || game_menu_pending());
}

/* the stage moved, resized, changed its DPI or came back from the taskbar: the host windows placed again */
static void gw_relayout(void)
{
    int i;
    if (!g_gw_on || g_gw_applying) {
        return;
    }
    if (g_gw_have_snap) {
        g_gw_applying = 1;
        (void)gw_apply(&g_gw_snap);
        g_gw_applying = 0;
        return;
    }
    for (i = 0; i < PNWIN_MAX; i++) {
        if (g_gw[i].key.used) {
            gw_place(&g_gw[i]);
        }
    }
}

/* NW-14 (OPT-DISPLAY-NATIVE-MENU's owner): the window the native game menu of Win16 window `owner` belongs on. With
 * the native windows in effect and admitted, the host window of that Win16 window (as the bar of the Win16 window in
 * Windows 3.1), or NULL while it is not made yet (made at the next show); otherwise the stage, as before. The menu's
 * state, text and commands stay w16's (game_menu_sync builds it from the model; the commands go back to w16). */
static HWND gw_menu_target(uint16_t owner)
{
    int i;
    if (!g_gw_on || g_gw_admit != PNWIN_ADMITTED || g_hwnd == NULL) {
        return g_hwnd;
    }
    if (g_gw_panels || (g_gw_main.on && g_gw_main.h16 == owner)) {
        return g_hwnd;                 /* NW-08: the map window's menu is the stage's, as its frame is; NW-10: the
                                          Amiga or Atari ST page's menu bar (cropped off) is the stage's native one */
    }
    for (i = 0; i < PNWIN_MAX; i++) {
        const GwSlot *s = &g_gw[i];
        if (s->key.used && s->hwnd != NULL && s->key.kind == PNWIN_KIND_WINDOW && s->key.h16 == owner) {
            return s->hwnd;
        }
    }
    return NULL;
}

/* NW-14: the native menu attached to host window h (on) or taken off it: its frame placed again around the same client
 * (the bar above it, or none) */
static void gw_menu_changed(HWND h, int on)
{
    GwSlot *s = gw_slot_of(h);
    if (s == NULL) {
        return;
    }
    s->menu = on != 0;
    memset(&s->fix, 0, sizeof s->fix);
    memset(&s->placed, 0, sizeof s->placed);
    gw_place(s);
}

/* NW-08: the bands (pnwin_bands) of the shown windows above slot `self` (-1: the stage, below every one), the lowest
 * window's first, so that where two meet the upper one's is drawn last; the count */
static int gw_bands(int self, PNWinBand *out, int max)
{
    int order[PNWIN_MAX];
    int n = 0;
    int nb = 0;
    int i;
    int zself = self >= 0 ? g_gw[self].z : PNWIN_MAX;
    if (!g_gw_on || g_gw_pause) {      /* FORUM-63: no host window shows during the pause */
        return 0;
    }
    for (i = 0; i < PNWIN_MAX; i++) {
        const GwSlot *s = &g_gw[i];
        int k;
        if (i == self || !s->key.used || !s->shown || s->key.kind != PNWIN_KIND_WINDOW || s->z >= zself) {
            continue;
        }
        for (k = n; k > 0 && g_gw[order[k - 1]].z < s->z; k--) {
            order[k] = order[k - 1];
        }
        order[k] = i;
        n++;
    }
    for (i = 0; i < n && nb + 4 <= max; i++) {
        nb += pnwin_bands(&g_gw[order[i]].cover, &g_gw[order[i]].v, g_vw, g_vh, &out[nb]);
    }
    return nb;
}

/* NW-08: part r (client coordinates) of a target that shows the view from (ox, oy) (the stage 0, 0; a host client its
 * view rectangle's corner; self as gw_bands) in one pass: the picture, and in the bands of the windows above it their
 * source lines repeated. Nothing black and no pixel drawn first one way, then another (NW-07 drew a host client, then
 * its covered parts black, and the stage, then black under each host window: the flicker, and the dark outline the
 * native frame's transparent sizing border showed: the user's "thin shadow") */
static void gw_paint(HDC dc, const RECT *r, int32_t ox, int32_t oy, int self)
{
    static PNWinBand b[PNWIN_MAX * 4];
    int nb;
    int k;
    if (r->left >= r->right || r->top >= r->bottom) {
        return;
    }
    if (g_memdc == NULL || g_bits == NULL) {
        (void)FillRect(dc, r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        return;
    }
    nb = gw_bands(self, b, PNWIN_MAX * 4);
    if (nb == 0) {
        (void)BitBlt(dc, r->left, r->top, r->right - r->left, r->bottom - r->top, g_memdc, ox + r->left, oy + r->top,
                     SRCCOPY);
        return;
    }
    {
        int saved = SaveDC(dc);
        for (k = 0; k < nb; k++) {
            (void)ExcludeClipRect(dc, b[k].r.l - ox, b[k].r.t - oy, b[k].r.r - ox, b[k].r.b - oy);
        }
        (void)BitBlt(dc, r->left, r->top, r->right - r->left, r->bottom - r->top, g_memdc, ox + r->left, oy + r->top,
                     SRCCOPY);
        if (saved != 0) {
            (void)RestoreDC(dc, saved);
        }
    }
    (void)SetStretchBltMode(dc, COLORONCOLOR);
    for (k = 0; k < nb; k++) {
        RECT p;
        RECT t;
        int w;
        int h;
        p.left = b[k].r.l - ox;
        p.top = b[k].r.t - oy;
        p.right = b[k].r.r - ox;
        p.bottom = b[k].r.b - oy;
        if (!IntersectRect(&t, &p, r)) {
            continue;
        }
        w = t.right - t.left;
        h = t.bottom - t.top;
        if (b[k].vert) {                       /* a row repeated downwards */
            (void)StretchBlt(dc, t.left, t.top, w, h, g_memdc, t.left + ox, b[k].src, w, 1, SRCCOPY);
        } else {                               /* a column repeated across */
            (void)StretchBlt(dc, t.left, t.top, w, h, g_memdc, b[k].src, t.top + oy, 1, h, SRCCOPY);
        }
        g_gw_stats.bands++;
    }
}

/* NW-08: the picture's damage d (view pixels) on a target as gw_paint's (cw x ch client pixels): its part, and the
 * part of each band whose source line d changed. The target's DC from *dc, got from hw at the first paint (*dc NULL);
 * the paints made */
static int gw_paint_damage(HWND hw, HDC *dc, const PresentRect *d, int32_t ox, int32_t oy, int32_t cx0, int32_t cw,
                           int32_t ch, int self)
{
    static PNWinBand b[PNWIN_MAX * 4];
    RECT c;
    RECT r;
    RECT dv;
    int n = 0;
    int nb;
    int k;
    c.left = cx0;                      /* NW-09c: the client's part that shows the view (cx0 .. cw) */
    c.top = 0;
    c.right = cw;
    c.bottom = ch;
    dv.left = d->l - ox;
    dv.top = d->t - oy;
    dv.right = d->r - ox;
    dv.bottom = d->b - oy;
    if (IntersectRect(&r, &dv, &c)) {
        if (*dc == NULL) {
            *dc = GetDC(hw);
        }
        if (*dc != NULL) {
            gw_paint(*dc, &r, ox, oy, self);
            n++;
        }
    }
    nb = gw_bands(self, b, PNWIN_MAX * 4);
    for (k = 0; k < nb; k++) {
        const PNWinBand *p = &b[k];
        RECT br;
        if (p->vert) {
            if (p->src < d->t || p->src >= d->b || p->r.r <= d->l || p->r.l >= d->r) {
                continue;
            }
            br.left = (p->r.l > d->l ? p->r.l : d->l) - ox;
            br.right = (p->r.r < d->r ? p->r.r : d->r) - ox;
            br.top = p->r.t - oy;
            br.bottom = p->r.b - oy;
        } else {
            if (p->src < d->l || p->src >= d->r || p->r.b <= d->t || p->r.t >= d->b) {
                continue;
            }
            br.left = p->r.l - ox;
            br.right = p->r.r - ox;
            br.top = (p->r.t > d->t ? p->r.t : d->t) - oy;
            br.bottom = (p->r.b < d->b ? p->r.b : d->b) - oy;
        }
        if (!IntersectRect(&r, &br, &c)) {
            continue;
        }
        if (*dc == NULL) {
            *dc = GetDC(hw);
        }
        if (*dc != NULL) {
            gw_paint(*dc, &r, ox, oy, self);
            n++;
        }
    }
    return n;
}

/* NW-08: the stage's part r of the picture (WM_PAINT) and its damage d (host_show) */
static void gw_stage_paint(HDC dc, const RECT *r)
{
    gw_paint(dc, r, 0, 0, -1);
}

static void gw_stage_damage(HDC dc, const PresentRect *d)
{
    HDC h = dc;
    (void)gw_paint_damage(g_hwnd, &h, d, 0, 0, 0, g_vw, g_vh, -1);
}

/* the picture's damage d (view pixels) shown by the host windows it meets */
static void gw_damage(const PresentRect *d)
{
    int i;
    if (!g_gw_on) {
        return;
    }
    for (i = 0; i < PNWIN_MAX; i++) {
        const GwSlot *s = &g_gw[i];
        HDC dc = NULL;
        if (!s->key.used || !s->shown || s->hwnd == NULL || !IsWindowVisible(s->hwnd) ||
            s->key.kind == PNWIN_KIND_PANEL) {
            continue;                  /* NW-10: a panel shows its own render (gw_panels_follow), not the view */
        }
        if (gw_paint_damage(s->hwnd, &dc, d, s->v.l - s->xl, s->v.t, s->xl, s->xl + (s->v.r - s->v.l),
                            s->v.b - s->v.t, i) > 0) {
            g_gw_stats.blits++;
        }
        if (s->xw > 0 && d->l < s->v.r && d->r > s->v.l && d->t < s->v.b && d->b > s->v.t &&
            (d->l <= s->v.l || d->r >= s->v.r)) {
            if (dc == NULL) {
                dc = GetDC(s->hwnd);
            }
            if (dc != NULL) {
                gw_extra(dc, s, d->t - s->v.t, d->b - s->v.t);   /* NW-09c: the panel's first or last column changed */
            }
        }
        if (dc != NULL) {
            ReleaseDC(s->hwnd, dc);
        }
    }
}

/* ---- NW-08: the stage's native scroll bars, the map window's own ---- */
/* the native windows are shown (in effect and admitted): the stage stands for the map window, its menu native */
static int gw_shown(void)
{
    return g_gw_on && (g_gw_admit == PNWIN_ADMITTED || g_gw_pause);   /* FORUM-63: kept through the pause */
}

/* the stage is the map window now (native windows in effect, admitted, the map window found) */
static int gw_maps(void)
{
    return g_gw_on && (g_gw_admit == PNWIN_ADMITTED || g_gw_pause) && g_gw_main.on && g_hwnd != NULL && !g_full;
}

/* ---- NW-08: the stage's client kept when it gains the map window's parts ----
 * The menu and the scroll bars the stage takes as the map window are taken from its client by Windows; the game
 * screen follows the client (F110) at the scale the game keeps, at least 640 x 480, so a client smaller than that
 * scaled the whole picture down (the probe of 2026-11-03 at --scale 1: 623 x 443, the status texts' dots lost). The
 * stage grows by the parts instead while it is a normal window (and moves back into its monitor's work area), and
 * shrinks by them when they go (maximized or minimized: its normal rectangle; full screen: the placement it returns
 * to). The remembered placement leaves the growth out (hw_placement), so it never adds up from run to run. */
static int gw_stage_normal(void)
{
    return g_hwnd != NULL && !g_full && !IsIconic(g_hwnd) &&
           (GetWindowLongPtrW(g_hwnd, GWL_STYLE) & WS_MAXIMIZE) == 0;
}

/* the normal stage larger by dw x dh (or smaller), kept in its monitor's work area when it grows */
static void gw_stage_grow(LONG dw, LONG dh)
{
    RECT w;
    MONITORINFO mi;
    if (!GetWindowRect(g_hwnd, &w)) {
        return;
    }
    w.right += dw;
    w.bottom += dh;
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if ((dw > 0 || dh > 0) && GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
        if (w.right > mi.rcWork.right) {
            LONG dx = w.right - mi.rcWork.right;
            if (dx > w.left - mi.rcWork.left) {
                dx = w.left - mi.rcWork.left;
            }
            if (dx > 0) {
                w.left -= dx;
                w.right -= dx;
            }
        }
        if (w.bottom > mi.rcWork.bottom) {
            LONG dy = w.bottom - mi.rcWork.bottom;
            if (dy > w.top - mi.rcWork.top) {
                dy = w.top - mi.rcWork.top;
            }
            if (dy > 0) {
                w.top -= dy;
                w.bottom -= dy;
            }
        }
    }
    (void)SetWindowPos(g_hwnd, NULL, w.left, w.top, w.right - w.left, w.bottom - w.top,
                       SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

/* a part gained (the client c0 before it): the stage grown back to that client, the growth kept in *k */
static void gw_keep_add(GwKeep *k, const RECT *c0)
{
    RECT c;
    RECT w0;
    RECT w1;
    k->on = 0;
    k->dw = 0;
    k->dh = 0;
    if (!gw_stage_normal() || !GetClientRect(g_hwnd, &c) || !GetWindowRect(g_hwnd, &w0)) {
        return;
    }
    if (c.right != c0->right || c.bottom != c0->bottom) {
        gw_stage_grow(c0->right - c.right, c0->bottom - c.bottom);
    }
    if (GetWindowRect(g_hwnd, &w1)) {
        k->on = 1;
        k->dw = (w1.right - w1.left) - (w0.right - w0.left);   /* what Windows gave (its largest window caps it) */
        k->dh = (w1.bottom - w1.top) - (w0.bottom - w0.top);
    }
}

/* the part gone: the stage shrunk by its kept growth (or its normal rectangle, as the placement says) */
static void gw_keep_drop(GwKeep *k)
{
    if (!k->on) {
        return;
    }
    k->on = 0;
    if (k->dw == 0 && k->dh == 0) {
        return;
    }
    if (gw_stage_normal()) {
        gw_stage_grow(-k->dw, -k->dh);
    } else if (g_full) {
        if (g_place.length == sizeof g_place) {
            g_place.rcNormalPosition.right -= k->dw;
            g_place.rcNormalPosition.bottom -= k->dh;
        }
    } else if (g_hwnd != NULL) {
        WINDOWPLACEMENT p;
        memset(&p, 0, sizeof p);
        p.length = sizeof p;
        if (GetWindowPlacement(g_hwnd, &p)) {
            p.rcNormalPosition.right -= k->dw;
            p.rcNormalPosition.bottom -= k->dh;
            p.flags = 0u;
            (void)SetWindowPlacement(g_hwnd, &p);
        }
    }
    k->dw = 0;
    k->dh = 0;
}

/* the stage destroyed: no bars, no growth (a later stage starts without them) */
static void gw_stage_gone(void)
{
    g_gw_bars = 0;
    memset(g_gw_bar, 0, sizeof g_gw_bar);
    memset(&g_gw_track, 0, sizeof g_gw_track);
    memset(&g_gw_keep_bars, 0, sizeof g_gw_keep_bars);
    memset(&g_gw_keep_menu, 0, sizeof g_gw_keep_menu);
    g_gw_bars_theme = -1;              /* NW-09 */
    g_gw_chrome = -1;
}

/* the growth the stage has now for its parts (hw_placement leaves it out) */
static void gw_kept(LONG *dw, LONG *dh)
{
    *dw = (g_gw_keep_bars.on ? g_gw_keep_bars.dw : 0) + (g_gw_keep_menu.on ? g_gw_keep_menu.dw : 0);
    *dh = (g_gw_keep_bars.on ? g_gw_keep_bars.dh : 0) + (g_gw_keep_menu.on ? g_gw_keep_menu.dh : 0);
}

static void gw_bar_give(int vert, const GwBar *b, int pos_only)
{
    SCROLLINFO si;
    memset(&si, 0, sizeof si);
    si.cbSize = sizeof si;
    si.fMask = pos_only ? SIF_POS : (SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL);
    if (b->on && b->max > b->min) {
        /* the page the client shows: the thumb in proportion, and Windows' positions min..max are the Win16 ones */
        si.nMin = b->min;
        si.nPage = (UINT)(b->page > 0 ? b->page : 1);
        si.nMax = b->max + (int)si.nPage - 1;
        si.nPos = b->pos;
    } else {
        si.nMin = 0;                       /* no bar, or nothing to scroll: shown disabled (the client keeps its size) */
        si.nMax = 0;
        si.nPage = 0;
        si.nPos = 0;
    }
    (void)SetScrollInfo(g_hwnd, vert ? SB_VERT : SB_HORZ, &si, TRUE);
}

/* NW-09 (the user's direction of 2026-11-03: "in this mode scroll bars have to conform OS theme"): the stage's native
 * scroll bars are Windows' own (no custom drawing); in the light mode they keep the system's visual style (no theme of
 * the stage's own), in the dark mode (the colour preference, F109, or Modern's dark chrome) the stage takes the
 * DarkMode_Explorer theme, whose scroll bars and size box are dark (with AllowDarkModeForWindow, theme_window, from
 * build 18362 on; earlier builds keep the light bars). Given when the bars come and again at every change of the mode
 * or the visual style (gw_theme: WM_SETTINGCHANGE, WM_THEMECHANGED); taken back when the bars go. */
static void gw_bars_theme(void)
{
    int want;
    if (g_hwnd == NULL) {
        return;
    }
    want = g_gw_bars ? (gw_chrome_mode() != 0) : -1;
    if (want == g_gw_bars_theme) {
        return;
    }
    if (want < 0 && g_gw_bars_theme < 0) {
        g_gw_bars_theme = want;
        return;
    }
    g_gw_bars_theme = want;
    g_gw_theming++;
    (void)SetWindowTheme(g_hwnd, want == 1 ? L"DarkMode_Explorer" : NULL, NULL);
    g_gw_theming--;
}

/* NW-09: the colour preference, Modern's chrome, the visual style, the caption font or high contrast changed: every
 * captioned host window's frame and title, and the stage's scroll bars again */
static void gw_theme(void)
{
    int i;
    int m;
    if (g_gw_theming) {
        return;                        /* the stage's own SetWindowTheme (gw_bars_theme) */
    }
    g_gw_theming++;
    m = gw_chrome_mode();
    g_gw_chrome = m;
    for (i = 0; i < 2; i++) {
        if (g_gw_tfont[i] != NULL) {
            (void)DeleteObject(g_gw_tfont[i]);   /* the caption fonts may have changed */
            g_gw_tfont[i] = NULL;
        }
    }
    if (g_gw_sfont != NULL) {
        (void)DeleteObject(g_gw_sfont);  /* NW-09b: and the strip's */
        g_gw_sfont = NULL;
    }
    if (g_gw_gfont != NULL) {
        (void)DeleteObject(g_gw_gfont);
        g_gw_gfont = NULL;
    }
    g_gw_gfont_none = 0;
    for (i = 0; i < PNWIN_MAX; i++) {
        GwSlot *s = &g_gw[i];
        if (!s->key.used || s->hwnd == NULL || s->key.chrome != PNWIN_CHROME_CAPTION) {
            continue;
        }
        gw_chrome_window(s->hwnd, m);
        gw_panel_chrome(s->hwnd, s);   /* NW-10 */
        (void)SetWindowPos(s->hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                                                      SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        gw_title(s, 1);
    }
    g_gw_theming--;
    if (g_gw_bars && g_gw_bars_theme >= 0) {
        g_gw_bars_theme = -2;          /* given again: the visual style may be a new one */
    }
    gw_bars_theme();
}

/* the pump's step (before input): the bars shown while the stage is the map window, hidden after; the range and
 * position the Win16 bars have now (not the position of a bar whose thumb is being dragged) */
static void gw_bars_sync(void)
{
    int want = gw_maps();
    int k;
    if (g_hwnd == NULL) {
        return;
    }
    if (g_gw_chrome != gw_chrome_mode()) {
        gw_theme();                    /* NW-09: the mode changed (the preference, Modern's chrome): frames, titles, bars */
    }
    if (want != g_gw_bars) {
        g_gw_bars = want;
        gw_bars_theme();               /* NW-09: the bars in the OS theme's mode (before they show) */
        memset(g_gw_bar, 0, sizeof g_gw_bar);
        if (!want && g_gw_track.on) {
            (void)KillTimer(g_hwnd, GW_BAR_TIMER);
            memset(&g_gw_track, 0, sizeof g_gw_track);
            if (GetCapture() == g_hwnd) {
                (void)ReleaseCapture();
            }
        }
        if (want) {
            gw_bar_give(0, &g_gw_bar[0], 0);   /* disabled until the Win16 range is read below */
            gw_bar_give(1, &g_gw_bar[1], 0);
            g_gw_bar[0].min = -1;              /* so that both are given once more below */
            g_gw_bar[1].min = -1;
        }
        {
            RECT c0;
            int had = GetClientRect(g_hwnd, &c0);
            (void)ShowScrollBar(g_hwnd, SB_BOTH, want ? TRUE : FALSE);   /* WM_SIZE: the client, the screen follow */
            if (want && had) {
                gw_keep_add(&g_gw_keep_bars, &c0);   /* the client kept: the stage grows by the bars */
            } else if (!want) {
                gw_keep_drop(&g_gw_keep_bars);
            }
        }
    }
    if (!want) {
        return;
    }
    for (k = 0; k < 2; k++) {
        GwBar b;
        memset(&b, 0, sizeof b);
        b.on = w16_native_scroll_info(k, &b.min, &b.max, &b.pos, &b.page);
        if (!b.on || g_gw_pause) {     /* FORUM-63: shown disabled while a full screen of the graphics covers the map */
            memset(&b, 0, sizeof b);
        }
        if (memcmp(&b, &g_gw_bar[k], sizeof b) == 0) {
            continue;
        }
        if (g_gw_track.on && g_gw_track.vert == k && g_gw_track.part == PNWIN_SB_THUMBTRACK &&
            b.on == g_gw_bar[k].on && b.min == g_gw_bar[k].min && b.max == g_gw_bar[k].max &&
            b.page == g_gw_bar[k].page) {
            continue;                          /* the thumb stays where it is dragged */
        }
        g_gw_bar[k] = b;
        gw_bar_give(k, &b, 0);
    }
}

/* one scroll code posted to the map window (as its own bar sends it) */
static void gw_bar_post(int vert, int code, int16_t pos)
{
    if (w16_native_scroll(vert, (uint16_t)code, pos)) {
        g_gw_stats.scrolls++;
    }
}

/* the bar's geometry now (Windows lays it out): its length, arrows and thumb, and the point's place along it */
static int gw_bar_at(int vert, POINT pt, int *at, int *len, int *arrow, int *tt, int *tb)
{
    SCROLLBARINFO sbi;
    memset(&sbi, 0, sizeof sbi);
    sbi.cbSize = sizeof sbi;
    if (!GetScrollBarInfo(g_hwnd, vert ? OBJID_VSCROLL : OBJID_HSCROLL, &sbi) ||
        (sbi.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_UNAVAILABLE | STATE_SYSTEM_OFFSCREEN)) != 0u) {
        return 0;
    }
    *at = vert ? pt.y - sbi.rcScrollBar.top : pt.x - sbi.rcScrollBar.left;
    *len = vert ? sbi.rcScrollBar.bottom - sbi.rcScrollBar.top : sbi.rcScrollBar.right - sbi.rcScrollBar.left;
    *arrow = sbi.dxyLineButton;
    *tt = sbi.xyThumbTop;
    *tb = sbi.xyThumbBottom;
    return 1;
}

/* a press on the stage's bar (WM_NCLBUTTONDOWN or its double click; the screen point): the part's code at once and
 * repeated while held (an arrow or the track), or the thumb's drag; no native loop runs. 1 when it was the bar's */
static int gw_bar_press(int vert, POINT pt)
{
    int at;
    int len;
    int arrow;
    int tt;
    int tb;
    int part;
    if (!g_gw_bars) {
        return 0;
    }
    if (g_gw_track.on || !g_gw_bar[vert].on || g_gw_bar[vert].max <= g_gw_bar[vert].min ||
        !gw_bar_at(vert, pt, &at, &len, &arrow, &tt, &tb)) {
        return 1;                              /* a disabled bar takes the click and does nothing */
    }
    part = pnwin_sb_part(at, len, arrow, tt, tb);
    if (part < 0) {
        return 1;
    }
    memset(&g_gw_track, 0, sizeof g_gw_track);
    g_gw_track.on = 1;
    g_gw_track.vert = vert;
    g_gw_track.part = part;
    g_gw_track.grab = at - tt;
    g_gw_track.pos = g_gw_bar[vert].pos;
    (void)SetCapture(g_hwnd);
    if (part != PNWIN_SB_THUMBTRACK) {
        gw_bar_post(vert, part, 0);
        (void)SetTimer(g_hwnd, GW_BAR_TIMER, GW_BAR_FIRST_MS, NULL);
    }
    return 1;
}

/* the repeat: the code again while the pointer stays on the part (the track: on the same side of the thumb now) */
static void gw_bar_timer(void)
{
    POINT pt;
    int at;
    int len;
    int arrow;
    int tt;
    int tb;
    if (!g_gw_track.on || g_gw_track.part == PNWIN_SB_THUMBTRACK) {
        (void)KillTimer(g_hwnd, GW_BAR_TIMER);
        return;
    }
    if (GetCursorPos(&pt) && gw_bar_at(g_gw_track.vert, pt, &at, &len, &arrow, &tt, &tb) &&
        pnwin_sb_part(at, len, arrow, tt, tb) == g_gw_track.part) {
        gw_bar_post(g_gw_track.vert, g_gw_track.part, 0);
    }
    g_gw_track.repeats++;
    (void)SetTimer(g_hwnd, GW_BAR_TIMER, GW_BAR_REPEAT_MS, NULL);
}

/* the stage's mouse while a press on its bar is followed (the capture is the stage's): the thumb follows the pointer
 * (SB_THUMBTRACK at each new position), the release ends it (SB_THUMBPOSITION after the thumb, then SB_ENDSCROLL, as
 * user_scrolltrack.c's). 1 when the message was the bar's (none reaches the game meanwhile) */
static int gw_bar_mouse(UINT msg)
{
    POINT pt;
    if (!g_gw_track.on) {
        return 0;
    }
    if (msg == WM_MOUSEMOVE && g_gw_track.part == PNWIN_SB_THUMBTRACK && GetCursorPos(&pt)) {
        int at;
        int len;
        int arrow;
        int tt;
        int tb;
        const GwBar *b = &g_gw_bar[g_gw_track.vert];
        if (gw_bar_at(g_gw_track.vert, pt, &at, &len, &arrow, &tt, &tb)) {
            int16_t np = (int16_t)pnwin_sb_thumb_pos(at - g_gw_track.grab, len, arrow, tb - tt, b->min, b->max);
            if (np != g_gw_track.pos) {
                GwBar shown = *b;
                g_gw_track.pos = np;
                shown.pos = np;
                gw_bar_give(g_gw_track.vert, &shown, 1);   /* the native thumb where it is dragged */
                gw_bar_post(g_gw_track.vert, PNWIN_SB_THUMBTRACK, np);
            }
        }
        return 1;
    }
    if (msg == WM_LBUTTONUP) {
        GwTrack t = g_gw_track;
        memset(&g_gw_track, 0, sizeof g_gw_track);
        (void)KillTimer(g_hwnd, GW_BAR_TIMER);
        if (GetCapture() == g_hwnd) {
            g_gw_track_ending++;
            (void)ReleaseCapture();
            g_gw_track_ending--;
        }
        if (t.part == PNWIN_SB_THUMBTRACK) {
            gw_bar_post(t.vert, PNWIN_SB_THUMBPOSITION, t.pos);
            g_gw_bar[t.vert].pos = (int16_t)-32768;   /* the bar's own position given again at the next sync */
        }
        gw_bar_post(t.vert, PNWIN_SB_ENDSCROLL, 0);
        return 1;
    }
    return 1;
}

/* the stage's capture changed (WM_CAPTURECHANGED): a press on the bar lost meanwhile ends as a release (the game sees
 * the end of the scroll). 1 when the capture was the bar's (the game's input had no press to lose) */
static int gw_bar_capture_changed(void)
{
    if (g_gw_track_ending) {
        return 1;
    }
    if (g_gw_track.on) {
        (void)gw_bar_mouse(WM_LBUTTONUP);
        return 1;
    }
    return 0;
}

/* ---- OPT-DISPLAY-NATIVE-WINDOWS-04/05: input ---- */
/* the stage point (client) for host window h's client point (cx, cy): the view pixel it shows (pnwin_point's input);
 * during a frame-part drag the Win16 part's pixel moved by the real pointer's screen movement */
/* NW-09: the magnetic edges of the dragged window: the pointer's movement (mx, my) moved further so that the window's
 * visible frame, moved (or sized at the dragged edges) by it, meets the nearest edge within the threshold
 * (pnwin_snap). The Win16 move or size loop then takes that point: its outline, then the window and its host window,
 * end there (at an integer scale k a Win16 pixel is k view pixels: the edges meet to within k - 1 pixels) */
static void gw_snap_adjust(int32_t *mx, int32_t *my)
{
    PresentRect m = g_gw_drag.ext0;
    int32_t dx;
    int32_t dy;
    int e = g_gw_drag.edges;
    int got;
    if (e == 0 || g_gw_drag.ntg <= 0) {
        return;
    }
    if (e & PNWIN_EDGE_L) {
        m.l += *mx;
    }
    if (e & PNWIN_EDGE_R) {
        m.r += *mx;
    }
    if (e & PNWIN_EDGE_T) {
        m.t += *my;
    }
    if (e & PNWIN_EDGE_B) {
        m.b += *my;
    }
    got = pnwin_snap(&m, e, g_gw_drag.tg, g_gw_drag.ntg, g_gw_drag.thr, &dx, &dy);
    if (got != 0) {
        *mx += dx;
        *my += dy;
        g_gw_snapst.snaps++;
        g_gw_snapst.edges = got;
        g_gw_snapst.dx = dx;
        g_gw_snapst.dy = dy;
    }
}

/* NW-09: the targets of a drag of slot s's part `part` (its visible frame at the press and the others') */
static void gw_snap_begin(const GwSlot *s, int part)
{
    int i;
    UINT dpi;
    g_gw_drag.edges = 0;
    g_gw_drag.ntg = 0;
    if (s == NULL || s->hwnd == NULL || (s->key.kind != PNWIN_KIND_WINDOW && s->key.kind != PNWIN_KIND_PANEL) ||
        s->key.chrome == PNWIN_CHROME_NONE) {
        return;
    }
    g_gw_drag.edges = pnwin_part_edges(part);
    if (g_gw_drag.edges == 0) {
        return;
    }
    gw_ext(s->hwnd, &g_gw_drag.ext0);
    for (i = 0; i < PNWIN_MAX; i++) {
        const GwSlot *o = &g_gw[i];
        if (o == s || !o->key.used || !o->shown || o->hwnd == NULL ||
            (o->key.kind != PNWIN_KIND_WINDOW && o->key.kind != PNWIN_KIND_PANEL) ||
            o->key.chrome == PNWIN_CHROME_NONE || !IsWindowVisible(o->hwnd)) {
            continue;
        }
        gw_ext(o->hwnd, &g_gw_drag.tg[g_gw_drag.ntg].r);
        g_gw_drag.tg[g_gw_drag.ntg++].kind = PNWIN_SNAP_WINDOW;
    }
    if (g_hwnd != NULL && gw_stage_shows()) {
        const PresentLayout *L = present_view_layout();
        RECT c;
        POINT o;
        o.x = 0;
        o.y = 0;
        if (GetClientRect(g_hwnd, &c) && ClientToScreen(g_hwnd, &o)) {
            PresentRect *in = &g_gw_drag.tg[g_gw_drag.ntg].r;
            /* inside: the play area, the picture's part of the client (the image less what lies outside the client) */
            in->l = c.left;
            in->t = c.top;
            in->r = c.right;
            in->b = c.bottom;
            if (s->key.kind == PNWIN_KIND_PANEL) {
                RECT a;
                gw_play_area(&a);      /* NW-10: the page's map part */
                in->l = a.left;
                in->t = a.top;
                in->r = a.right;
                in->b = a.bottom;
            } else if (L != NULL) {
                in->l = L->ox > in->l ? L->ox : in->l;
                in->t = L->oy > in->t ? L->oy : in->t;
                in->r = L->ox + L->sw < in->r ? L->ox + L->sw : in->r;
                in->b = L->oy + L->sh < in->b ? L->oy + L->sh : in->b;
            }
            in->l += o.x;
            in->t += o.y;
            in->r += o.x;
            in->b += o.y;
            g_gw_drag.tg[g_gw_drag.ntg++].kind = PNWIN_SNAP_INSIDE;
        }
        gw_ext(g_hwnd, &g_gw_drag.tg[g_gw_drag.ntg].r);   /* outside: the stage's visible frame */
        g_gw_drag.tg[g_gw_drag.ntg++].kind = PNWIN_SNAP_OUTSIDE;
    }
    dpi = GetDpiForWindow(s->hwnd);
    g_gw_drag.thr = MulDiv(GW_SNAP_PX, dpi != 0u ? (int)dpi : 96, 96);
    g_gw_snapst.threshold = g_gw_drag.thr;
}

static void gw_stage_point(HWND h, const GwSlot *s, int32_t cx, int32_t cy, int32_t *x, int32_t *y)
{
    if (g_gw_drag.on) {
        POINT p;
        int32_t mx;
        int32_t my;
        p.x = cx;
        p.y = cy;
        (void)ClientToScreen(h, &p);
        mx = p.x - g_gw_drag.down.x;
        my = p.y - g_gw_drag.down.y;
        gw_snap_adjust(&mx, &my);      /* NW-09 */
        *x = g_gw_drag.vx + mx;
        *y = g_gw_drag.vy + my;
    } else if (s != NULL && h != g_hwnd) {
        *x = gw_view_x(s, cx);         /* NW-09c: the added width is the panel's last column */
        *y = s->v.t + cy;
        if (s->key.kind == PNWIN_KIND_PANEL && s->pn > 1) {
            *x = s->v.l + (*x - s->v.l) / s->pn;   /* MODERN-56: a magnified panel's view point */
            *y = s->v.t + (*y - s->v.t) / s->pn;
        }
    } else {
        *x = cx;
        *y = cy;
    }
}

/* one mouse message into the stage's path, the capture (if taken) for window h */
static void gw_deliver(HWND h, UINT msg, WPARAM keys, int32_t x, int32_t y)
{
    HWND was = g_gw_input;
    g_gw_input = h;
    mouse(msg, keys, (LPARAM)(((uint32_t)(uint16_t)(int16_t)y << 16) | (uint32_t)(uint16_t)(int16_t)x));
    g_gw_input = was;
    g_gw_stats.inputs++;
}

/* the stage's own mouse messages during a frame-part drag (the capture handed to it): the drag's point. 1 when *l
 * was changed */
static int gw_drag_map(LPARAM *l)
{
    int32_t x;
    int32_t y;
    if (!g_gw_drag.on || g_hwnd == NULL) {
        return 0;
    }
    gw_stage_point(g_hwnd, NULL, (int32_t)(short)(*l & 0xFFFF), (int32_t)(short)((*l >> 16) & 0xFFFF), &x, &y);
    *l = (LPARAM)(((uint32_t)(uint16_t)(int16_t)y << 16) | (uint32_t)(uint16_t)(int16_t)x);
    return 1;
}

/* the end of a drag after its release is delivered */
static void gw_drag_end(void)
{
    g_gw_drag.on = 0;
}

/* a press on native frame part `part` of host window h (the screen point pt): the Win16 part's press, the drag begun.
 * 0, or -1 refused (no such part, or no pixel of it visible) */
static int gw_part_press(HWND h, const GwSlot *s, int part, POINT pt)
{
    const PresentLayout *L = present_view_layout();
    int32_t vx;
    int32_t vy;
    if (s == NULL || part < 0) {
        return -1;                     /* not a part of the Win16 frame (a plain border): nothing */
    }
    if ((s->parts & (1u << part)) == 0u || L == NULL || pnwin_view_point(L, s->ax[part], s->ay[part], &vx, &vy) == 0) {
        g_gw_stats.refused++;
        (void)MessageBeep(MB_OK);
        return -1;
    }
    gw_part_token(s, part, 1);         /* NW-09d */
    g_gw_drag.on = 1;
    g_gw_drag.down = pt;
    g_gw_drag.vx = vx;
    g_gw_drag.vy = vy;
    gw_snap_begin(s, part);            /* NW-09: the magnetic edges' targets */
    (void)SetCapture(h);
    present_pop_raw(1);                /* MODERN-47: the Win16 part's 1:1 point (its drag follows the press) */
    gw_deliver(h, WM_LBUTTONDOWN, MK_LBUTTON, vx, vy);
    present_pop_raw(0);
    g_gw_stats.parts++;
    return 0;
}

/* the close button of a window other than the game's main window: a double click on its Win16 system-menu box */
static void gw_close_other(HWND h, const GwSlot *s)
{
    const PresentLayout *L = present_view_layout();
    int32_t vx;
    int32_t vy;
    int i;
    if (s == NULL || (s->parts & (1u << PNWIN_PART_SYSMENU)) == 0u || L == NULL ||
        pnwin_view_point(L, s->ax[PNWIN_PART_SYSMENU], s->ay[PNWIN_PART_SYSMENU], &vx, &vy) == 0) {
        g_gw_stats.refused++;
        (void)MessageBeep(MB_OK);
        return;
    }
    gw_part_token(s, PNWIN_PART_SYSMENU, 4);   /* NW-09d */
    present_pop_raw(1);                /* MODERN-47 */
    for (i = 0; i < 2; i++) {
        gw_deliver(h, WM_LBUTTONDOWN, MK_LBUTTON, vx, vy);
        gw_deliver(h, WM_LBUTTONUP, 0, vx, vy);
    }
    present_pop_raw(0);
    if (GetCapture() == h) {
        (void)ReleaseCapture();
    }
    g_gw_stats.parts++;
}

/* NW-09b: a right click on a compact window's strip: one click on its Win16 system-menu box (its menu opens) */
static void gw_sysmenu_other(HWND h, const GwSlot *s)
{
    const PresentLayout *L = present_view_layout();
    int32_t vx;
    int32_t vy;
    if (s == NULL || (s->parts & (1u << PNWIN_PART_SYSMENU)) == 0u || L == NULL ||
        pnwin_view_point(L, s->ax[PNWIN_PART_SYSMENU], s->ay[PNWIN_PART_SYSMENU], &vx, &vy) == 0) {
        g_gw_stats.refused++;
        (void)MessageBeep(MB_OK);
        return;
    }
    gw_part_token(s, PNWIN_PART_SYSMENU, 2);   /* NW-09d */
    present_pop_raw(1);                /* MODERN-47 */
    gw_deliver(h, WM_LBUTTONDOWN, MK_LBUTTON, vx, vy);
    gw_deliver(h, WM_LBUTTONUP, 0, vx, vy);
    present_pop_raw(0);
    if (GetCapture() == h) {
        (void)ReleaseCapture();
    }
    g_gw_stats.parts++;
}

/* NW-09b: the close button's press followed until its release (the capture held): the release over it closes */
static int gw_close_mouse(HWND h, GwSlot *s, UINT msg, LPARAM l)
{
    POINT p;
    RECT st;
    RECT cl;
    int in;
    p.x = (short)(l & 0xFFFF);
    p.y = (short)((l >> 16) & 0xFFFF);
    (void)ClientToScreen(h, &p);
    in = gw_strip_at(s, &st, &cl) && PtInRect(&cl, p);
    if (msg == WM_MOUSEMOVE) {
        if (in != s->close_in) {
            s->close_in = in;
            gw_strip_paint(s);
        }
        return 0;
    }
    if (msg == WM_LBUTTONUP) {
        if (GetCapture() == h) {
            (void)ReleaseCapture();    /* WM_CAPTURECHANGED ends the press */
        }
        s->close_down = 0;
        s->close_in = 0;
        s->close_hot = in && gw_close_hot_now(s);   /* released off it: not red */
        gw_strip_paint(s);
        if (in) {
            if (s->has_menu) {
                exit_request(HW_QUIT_WM_CLOSE);
            } else {
                gw_close_other(h, s);
            }
        }
    }
    return 0;
}

/* ---- NW-10: a panel's own drag (it is no Win16 window: the host moves it) ----
 * A press on the strip takes the capture; the outline (NW-09e's: three page pixels wide at the view scale, every other
 * cell black and white) is the panel's visible frame at the press moved by the pointer, with the magnetic edges of a
 * Win16 window's drag (gw_snap_begin / gw_snap_adjust: the other host windows, the play area, the stage's frame); the
 * release places the panel exactly on the outline and remembers its place (g_gw_panel; the settings hook writes it to
 * civ64.cfg); a lost capture or Escape cancels it (the panel stays). The game sees none of it. */
static int32_t gw_panel_bw(void)
{
    const PresentLayout *L = present_view_layout();
    int32_t bw = 3;
    if (L != NULL) {
        bw = L->policy == PRESENT_INTEGER ? 3 * L->kx : (L->w > 0 ? (int32_t)MulDiv(3, L->sw, L->w) : 3);
    }
    return bw < 1 ? 1 : bw;
}

static void gw_pdrag_at(POINT p, RECT *r)
{
    int32_t mx = p.x - g_gw_pdrag.down.x;
    int32_t my = p.y - g_gw_pdrag.down.y;
    gw_snap_adjust(&mx, &my);
    r->left = g_gw_pdrag.ext0.l + mx;
    r->top = g_gw_pdrag.ext0.t + my;
    r->right = g_gw_pdrag.ext0.r + mx;
    r->bottom = g_gw_pdrag.ext0.b + my;
}

static void gw_pdrag_begin(HWND h, GwSlot *s, POINT pt)
{
    g_gw_pdrag.on = 1;
    g_gw_pdrag.slot = (int)(s - g_gw);
    g_gw_pdrag.down = pt;
    gw_ext(h, &g_gw_pdrag.ext0);
    gw_snap_begin(s, PNWIN_PART_CAPTION);   /* the targets; g_gw_drag.on stays 0 (no Win16 drag) */
    (void)SetCapture(h);
    gw_pdrag_at(pt, &g_gw_pdrag.now);
    gw_outline_show(&g_gw_pdrag.now, gw_panel_bw());
}

static void gw_pdrag_move(POINT pt)
{
    if (!g_gw_pdrag.on) {
        return;
    }
    gw_pdrag_at(pt, &g_gw_pdrag.now);
    g_gw_pdrag.moves++;
    gw_outline_show(&g_gw_pdrag.now, gw_panel_bw());
}

static void gw_pdrag_cancel(void)
{
    if (!g_gw_pdrag.on) {
        return;
    }
    g_gw_pdrag.on = 0;
    g_gw_pdrag.cancels++;
    gw_outline_hide();
}

static void gw_pdrag_drop(HWND h, POINT pt)
{
    GwSlot *s;
    RECT r;
    RECT a;
    POINT co;
    POINT o;
    GwPanelPlace *pl;
    if (!g_gw_pdrag.on) {
        return;
    }
    g_gw_pdrag.on = 0;                 /* first: the capture's release is no cancel */
    gw_pdrag_at(pt, &r);
    gw_outline_hide();
    if (GetCapture() == h) {
        (void)ReleaseCapture();
    }
    s = &g_gw[g_gw_pdrag.slot];
    co.x = 0;
    co.y = 0;
    o.x = 0;
    o.y = 0;
    if (s->hwnd != h || !s->key.used || g_hwnd == NULL || !ClientToScreen(h, &co) || !ClientToScreen(g_hwnd, &o)) {
        return;
    }
    gw_play_area(&a);
    pl = &g_gw_panel[gw_panel_index(s)];
    pl->set = 1;
    pl->x = co.x + (r.left - g_gw_pdrag.ext0.l) - o.x;
    pl->y = co.y + (r.top - g_gw_pdrag.ext0.t) - o.y;
    pl->dock_r = r.right == o.x + a.right;    /* dropped on the play area's right or bottom edge: it follows it */
    pl->dock_b = r.bottom == o.y + a.bottom;
    g_gw_pdrag.drops++;
    memset(&s->placed, 0, sizeof s->placed);
    gw_place(s);
    if (gw_panel_index(s) == 0) {
        const GwSlot *st = gw_panel_slot(PNWIN_PANEL_STATUS);
        if (st != NULL && !g_gw_panel[1].set) {
            gw_place((GwSlot *)st);    /* the status panel's default place is below the World Map's */
        }
    }
    if (g_settings_hook != NULL) {
        g_settings_hook();             /* civ64.cfg: native_panels */
    }
}

static LRESULT CALLBACK gw_wndproc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    GwSlot *s = gw_slot_of(h);
    if (h == g_game_menu_wnd) {
        game_menu_note(msg, w);                /* MODERN-28: the speed log's steps of the game's menu loop */
    }
    if (s != NULL && s->key.kind == PNWIN_KIND_PANEL) {
        /* NW-10: a panel: its strip moves it (the host's drag); its client is the page's panel, whose mouse is the
         * stage's at the panel's view pixels (left of and above the stage's client); no close, no sizing, no menu */
        switch (msg) {
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (w == HTCAPTION && !g_gw_pdrag.on) {
                POINT pt;
                pt.x = (short)(l & 0xFFFF);
                pt.y = (short)((l >> 16) & 0xFFFF);
                gw_pdrag_begin(h, s, pt);
            }
            return 0;
        case WM_MOUSEMOVE:
        case WM_LBUTTONUP:
            if (g_gw_pdrag.on) {
                POINT pt;
                pt.x = (short)(l & 0xFFFF);
                pt.y = (short)((l >> 16) & 0xFFFF);
                (void)ClientToScreen(h, &pt);
                if (msg == WM_MOUSEMOVE) {
                    gw_pdrag_move(pt);
                } else {
                    gw_pdrag_drop(h, pt);
                }
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            if (g_gw_pdrag.on) {
                return 0;
            }
            break;
        case WM_KEYDOWN:
            if (g_gw_pdrag.on && w == VK_ESCAPE) {
                if (GetCapture() == h) {
                    (void)ReleaseCapture();
                }
                gw_pdrag_cancel();
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
            if (g_gw_pdrag.on) {
                gw_pdrag_cancel();
                return 0;
            }
            break;
        case WM_NCRBUTTONUP:
            return 0;                  /* no system menu */
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            if (dc != NULL) {
                if (s->pdc != NULL) {
                    (void)BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
                                 ps.rcPaint.bottom - ps.rcPaint.top, s->pdc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
                } else {
                    (void)FillRect(dc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
                }
            }
            EndPaint(h, &ps);
            return 0;
        }
        default:
            break;
        }
    }
    {
        LRESULT r;
        if (s != NULL && s->menu && game_menu_bar_msg(h, msg, w, l, &r)) {
            return r;                  /* NW-14: the native game menu's bar on this window, as on the stage */
        }
    }
    switch (msg) {
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP: {
        int32_t x;
        int32_t y;
        if (s != NULL && s->close_down) {
            return gw_close_mouse(h, s, msg, l);   /* NW-09b: the strip's close button pressed */
        }
        if (s != NULL && s->close_hot) {
            gw_close_hover(s, 0);      /* NW-09b: the pointer in the client: off the close button */
        }
        gw_stage_point(h, s, (int32_t)(short)(l & 0xFFFF), (int32_t)(short)((l >> 16) & 0xFFFF), &x, &y);
        if (s == NULL && !g_gw_drag.on) {
            return 0;                  /* a stale window: nothing */
        }
        gw_deliver(h, msg, w, x, y);
        cursor_show_at(x, y, 0);       /* the torch over a menu area, also during the capture */
        if (msg == WM_LBUTTONUP && g_gw_drag.on) {
            gw_drag_end();
            if (GetCapture() == h) {
                (void)ReleaseCapture();
            }
        }
        return 0;
    }
    case WM_MOUSEWHEEL:                /* "scroll inactive windows": the stage's wheel (screen point) */
        if (g_hwnd != NULL) {
            return SendMessageW(g_hwnd, msg, w, l);
        }
        return 0;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK: {
        POINT pt;
        pt.x = (short)(l & 0xFFFF);
        pt.y = (short)((l >> 16) & 0xFFFF);
        if (w == HTCLOSE) {
            if (s != NULL && s->compact) {
                s->close_down = 1;     /* NW-09b: pressed; the release over it closes (gw_close_mouse) */
                s->close_in = 1;
                (void)SetCapture(h);
                gw_strip_paint(s);
                return 0;
            }
            if (s != NULL && s->has_menu) {
                exit_request(HW_QUIT_WM_CLOSE);   /* the game's main window: the civ64 window's close path */
            } else {
                gw_close_other(h, s);
            }
            return 0;
        }
        (void)gw_part_press(h, s, pnwin_part_of_hit((int)w), pt);
        return 0;
    }
    case WM_NCRBUTTONUP:
        if (s != NULL && s->compact && (w == HTCAPTION || w == HTCLOSE)) {
            gw_sysmenu_other(h, s);    /* NW-09b: the strip's right click: the Win16 system menu */
        }
        return 0;
    case WM_NCMOUSEMOVE:
        if (s != NULL && s->compact) {
            TRACKMOUSEEVENT t;
            t.cbSize = sizeof t;
            t.dwFlags = TME_LEAVE | TME_NONCLIENT;
            t.hwndTrack = h;
            t.dwHoverTime = 0u;
            (void)TrackMouseEvent(&t); /* NW-09b: at every move (a capture cancels it without a leave) */
            gw_close_hover(s, w == HTCLOSE);
            return 0;                  /* (no default caption-button tracking: there is no Windows caption) */
        }
        break;
    case WM_NCMOUSELEAVE:
    case WM_MOUSELEAVE:
        if (s != NULL && s->compact) {
            gw_close_hover(s, 0);      /* NW-09b: the pointer left the frame or the window */
            return 0;
        }
        break;
    case WM_NCRBUTTONDOWN:
    case WM_NCMBUTTONDOWN:
    case WM_NCMBUTTONUP:
    case WM_CONTEXTMENU:
        return 0;                      /* no native window menu: the Win16 one is the icon's */
    case WM_CAPTURECHANGED:
        if (s != NULL && s->close_down) {
            s->close_down = 0;         /* NW-09b: the close button's press ends (released or taken) */
            s->close_in = 0;
            s->close_hot = gw_close_hot_now(s);
            gw_strip_paint(s);
            return 0;
        }
        if ((HWND)l != g_hwnd && !gw_owns((HWND)l)) {
            PiOut o;
            g_gw_drag.on = 0;
            pi_arrive_capture_lost(&o);
            arrived(&o);
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT && s != NULL) {
            POINT pt;
            if (GetCursorPos(&pt) && ScreenToClient(h, &pt)) {
                int32_t vx = gw_view_x(s, pt.x);
                int32_t vy = s->v.t + pt.y;
                if (s->key.kind == PNWIN_KIND_PANEL && s->pn > 1) {
                    vx = s->v.l + (vx - s->v.l) / s->pn;   /* MODERN-56 */
                    vy = s->v.t + (vy - s->v.t) / s->pn;
                }
                cursor_show_at(vx, vy, 1);
                return TRUE;
            }
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (dc != NULL) {
            if (s != NULL) {
                RECT own = ps.rcPaint;
                int32_t vw = s->v.r - s->v.l;
                if (s->xw > 0) {
                    own.left = own.left < s->xl ? s->xl : own.left;   /* NW-09c: the view's part; the added width */
                    own.right = own.right > s->xl + vw ? s->xl + vw : own.right;   /* the panel's edge columns */
                    if (ps.rcPaint.left < s->xl || ps.rcPaint.right > s->xl + vw) {
                        gw_extra(dc, s, ps.rcPaint.top, ps.rcPaint.bottom);
                    }
                }
                gw_paint(dc, &own, s->v.l - s->xl, s->v.t, (int)(s - g_gw));   /* NW-08 */
            } else {
                (void)FillRect(dc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_NCCALCSIZE:
        if (s != NULL && s->compact) {
            /* NW-09b: the sizing frame's sides and bottom as Windows makes them, the top the strip */
            RECT *r = w ? &((NCCALCSIZE_PARAMS *)l)->rgrc[0] : (RECT *)l;
            LONG top = r->top;
            LRESULT res = DefWindowProcW(h, msg, w, l);
            LONG ftop = gw_thick() && r->top > top ? r->top - top : 0;   /* FORUM-63: the frame's own top stays */
            r->top = top + ftop + gw_cap_px(gw_dpi_of(h));
            if (r->bottom < r->top) {
                r->bottom = r->top;
            }
            return res;
        }
        break;
    case WM_NCPAINT:
        if (s != NULL && s->compact) {
            /* NW-09b: the frame's own painting outside the strip (nothing of it flashes under the strip), then the
             * strip */
            RECT st;
            RECT cl;
            if (gw_strip_at(s, &st, &cl)) {
                RECT wr;
                HRGN all = NULL;
                HRGN rest = CreateRectRgn(0, 0, 0, 0);
                HRGN sr = CreateRectRgnIndirect(&st);
                (void)GetWindowRect(h, &wr);
                if (w == 1u) {
                    all = CreateRectRgnIndirect(&wr);
                } else {
                    all = CreateRectRgn(0, 0, 0, 0);
                    if (all != NULL) {
                        (void)CombineRgn(all, (HRGN)w, NULL, RGN_COPY);
                    }
                }
                if (all != NULL && rest != NULL && sr != NULL && CombineRgn(rest, all, sr, RGN_DIFF) != ERROR) {
                    (void)DefWindowProcW(h, msg, (WPARAM)rest, l);
                }
                if (all != NULL) {
                    (void)DeleteObject(all);
                }
                if (rest != NULL) {
                    (void)DeleteObject(rest);
                }
                if (sr != NULL) {
                    (void)DeleteObject(sr);
                }
            } else {
                (void)DefWindowProcW(h, msg, w, l);
            }
            gw_strip_paint(s);
            return 0;
        }
        break;
    case WM_PRINT:
        if (s != NULL && s->compact) {
            /* NW-09b: a capture of the window (PrintWindow): the strip too */
            LRESULT res = DefWindowProcW(h, msg, w, l);
            RECT st;
            RECT cl;
            RECT wr;
            if ((l & PRF_NONCLIENT) != 0 && gw_strip_at(s, &st, &cl) && GetWindowRect(h, &wr)) {
                gw_strip_draw(s, (HDC)w, st.left - wr.left, st.top - wr.top, &st, &cl);
            }
            return res;
        }
        break;
    case WM_NCHITTEST: {
        LRESULT r;
        if (s != NULL && s->compact) {
            POINT pt;
            pt.x = (short)(l & 0xFFFF);
            pt.y = (short)((l >> 16) & 0xFFFF);
            r = gw_strip_hit(s, pt);   /* NW-09b: the strip's parts */
            if (r != HTNOWHERE) {
                return r;
            }
            if (gw_outside(h, pt)) {
                return HTTRANSPARENT;  /* NW-09d: outside the visible frame (Windows' invisible sizing border): the
                                          stage beneath takes the mouse */
            }
            r = gw_edge_hit(h, s, pt); /* NW-09d: the sizing edges inside the visible frame */
            if (r != HTNOWHERE) {
                return r;
            }
            r = DefWindowProcW(h, msg, w, l);
            if (gw_thick() && s->sizable && (r == HTTOP || r == HTTOPLEFT || r == HTTOPRIGHT)) {
                return r;              /* FORUM-63: the frame's own top part above the strip sizes */
            }
            return r == HTCLIENT ? HTCLIENT : HTBORDER;
        }
        r = DefWindowProcW(h, msg, w, l);
        if (s == NULL || s->key.kind == PNWIN_KIND_MENU || r == HTCLIENT) {
            return HTCLIENT;           /* 04: the client's own input */
        }
        if (s->key.kind == PNWIN_KIND_WINDOW) {
            POINT pt;
            pt.x = (short)(l & 0xFFFF);
            pt.y = (short)((l >> 16) & 0xFFFF);
            if (gw_outside(h, pt)) {
                return HTTRANSPARENT;  /* NW-09d: outside the visible frame: the stage */
            }
        }
        if (r == HTCLOSE || pnwin_part_of_hit((int)r) >= 0) {
            return r;                  /* 05: a part of the Win16 frame */
        }
        if (r == HTMENU && s->menu) {
            return r;                  /* NW-14: the native game menu's bar */
        }
        return HTBORDER;
    }
    case WM_MOUSEACTIVATE:             /* the keyboard's owner, the civ64 window, comes to the front; this one is never
                                          activated */
        if (g_hwnd != NULL && GetForegroundWindow() != g_hwnd) {
            (void)SetForegroundWindow(g_hwnd);
        }
        return MA_NOACTIVATE;
    case WM_NCACTIVATE: {              /* the caption as the bridge wants it: the Win16 active window */
        LRESULT r;
        if (s != NULL && s->compact) {
            r = DefWindowProcW(h, msg, (WPARAM)s->active, -1);   /* NW-09b: no default repaint; the strip's own */
            gw_close_check(s);
            gw_strip_paint(s);
            return r;
        }
        r = DefWindowProcW(h, msg, (WPARAM)(s != NULL && s->active), l);
        if (s != NULL && s->menu && bar_dark(h)) {
            bar_line(h);               /* NW-14: FB-1's line under the dark bar, as on the stage */
        }
        return r;
    }
    case WM_SYSCOMMAND:
        switch (w & 0xFFF0u) {
        case SC_MOUSEMENU:             /* NW-14: the game's menu loop on this window's bar (game_menu_track) */
        case SC_KEYMENU:
            if (g_game_menu_tracking && s != NULL && s->menu) {
                return DefWindowProcW(h, msg, w, l);
            }
            return 0;
        case SC_CLOSE:
            if (s != NULL && s->has_menu) {
                exit_request(HW_QUIT_WM_CLOSE);   /* the game window's close: the civ64 window's own path */
            }
            return 0;
        default:
            return 0;                  /* the native move/size loops and window menu never run (05: the Win16 ones) */
        }
    case WM_CLOSE:
        if (s != NULL && s->has_menu) {
            exit_request(HW_QUIT_WM_CLOSE);
        }
        return 0;
    case WM_DPICHANGED:                /* the client keeps the stage's pixels; the frame at the new DPI */
        if (s != NULL) {
            memset(&s->placed, 0, sizeof s->placed);
            gw_place(s);
        }
        return 0;
    case WM_DESTROY:
        if (g_game_menu_wnd == h) {
            /* NW-14: destroyed from elsewhere: the native menu kept (a window's destruction would destroy its menu);
             * attached again at the next sync */
            if (g_game_menu != NULL && GetMenu(h) == g_game_menu) {
                (void)SetMenu(h, NULL);
            }
            g_game_menu_wnd = NULL;
        }
        break;
    case WM_NCDESTROY:
        if (s != NULL && !g_gw_destroying) {
            /* destroyed from elsewhere (the stage went first): the slot forgets it, the identity stays until the
             * next sync, which makes a new one if the Win16 window is still there */
            s->hwnd = NULL;
            s->key.used = 0;
            s->shown = 0;
        }
        break;
    default:
        break;
    }
    return DefWindowProcW(h, msg, w, l);
}

/* ---- the transition's part (display_prepare / display_publish / display_retire) ---- */
static void gw_publish(int on)
{
    if (on == g_gw_on) {
        return;
    }
    g_gw_on = on;
    g_gw_admit = -1;
    present_set_native_panels(on);     /* NW-10: the Amiga and Atari ST play page lays out for its panels' windows */
    if (!on) {
        g_gw_panels = 0;
        g_gw_pfill = 0;
        g_gw_pause = 0;                /* FORUM-63 */
        g_gw_norder = 0;             /* the stage shows every window again; the host windows go at retire */
        w16_native_map_want(0);        /* NW-08: the map window back in its rectangle; its bars go at the pump */
        w16_native_frameless_fn = NULL;   /* NW-09d: the frames drawn by w16 again (at the pump) */
        w16_native_track_fn = NULL;       /* NW-09e: w16's own outline again */
        gw_outline_hide();
        memset(&g_gw_main, 0, sizeof g_gw_main);
    }
    if (g_hwnd != NULL) {
        (void)InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

/* a failure's fallback, at a boundary (outside the observer's guard) */
static int gw_take_failure(void)
{
    int f = g_gw_failed;
    g_gw_failed = 0;
    return f;
}

/* ---- tests and diagnostics (host_win32.h) ---- */
void hw_set_native_windows_dev(int on)
{
    g_gw_dev_set = on < 0 ? -1 : (on != 0);
}

int hw_native_windows_apply(const PNWinSnap *snap)
{
    int r;
    if (!g_gw_on || g_hwnd == NULL || g_gw_applying) {
        return -1;
    }
    g_gw_applying = 1;
    r = gw_apply(snap);
    g_gw_applying = 0;
    return r;
}

int hw_native_windows(HwNativeWindow *out, int max)
{
    int i;
    int n = 0;
    for (i = 0; i < PNWIN_MAX; i++) {
        const GwSlot *s = &g_gw[i];
        if (!s->key.used) {
            continue;
        }
        if (n < max) {
            HwNativeWindow *o = &out[n];
            memset(o, 0, sizeof *o);
            o->h16 = s->key.h16;
            o->serial = s->key.serial;
            o->kind = s->key.kind;
            o->chrome = s->key.chrome;
            o->hwnd = s->hwnd;
            o->shown = s->shown;
            o->visible = s->hwnd != NULL && IsWindowVisible(s->hwnd);
            o->active = s->active;
            o->style = s->style;
            o->view.l = s->v.l;
            o->view.t = s->v.t;
            o->view.r = s->v.r;
            o->view.b = s->v.b;
            o->cover.l = s->cover.l;
            o->cover.t = s->cover.t;
            o->cover.r = s->cover.r;
            o->cover.b = s->cover.b;
            o->ncovered = s->ncov;
            o->extra_w = s->xw;
            o->extra_l = s->xl;
            o->outer_l = s->placed.left;
            o->outer_t = s->placed.top;
            o->outer_r = s->placed.right;
            o->outer_b = s->placed.bottom;
            o->menu = s->menu && g_game_menu_wnd == s->hwnd;
            o->look = s->look;         /* NW-10 */
        }
        n++;
    }
    return n;
}

void hw_native_windows_stats(HwNativeWindowsStats *out)
{
    *out = g_gw_stats;
    out->on = g_gw_on;
    out->admission = g_gw_admit;
}

int hw_native_windows_failure(void)
{
    return g_gw_failure;
}

void hw_native_windows_fail_next(int n)
{
    g_gw_fail_next = n < 0 ? 0 : n;
}

void hw_native_windows_reset_stats(void)
{
    memset(&g_gw_stats, 0, sizeof g_gw_stats);
    memset(&g_gw_snapst, 0, sizeof g_gw_snapst);   /* NW-09 */
    g_gw_failure = HW_GW_FAIL_NONE;
}

int hw_native_windows_main(uint16_t *h16, uint32_t *serial)
{
    *h16 = g_gw_main.on ? g_gw_main.h16 : 0u;
    *serial = g_gw_main.on ? g_gw_main.serial : 0u;
    return g_gw_main.on;
}

int hw_native_windows_bars(HwNativeBar *horz, HwNativeBar *vert)
{
    HwNativeBar *o[2];
    int k;
    o[0] = horz;
    o[1] = vert;
    for (k = 0; k < 2; k++) {
        if (o[k] != NULL) {
            o[k]->on = g_gw_bars && g_gw_bar[k].on;
            o[k]->min = g_gw_bar[k].min;
            o[k]->max = g_gw_bar[k].max;
            o[k]->pos = g_gw_bar[k].pos;
            o[k]->page = g_gw_bar[k].page;
        }
    }
    return g_gw_bars;
}

void hw_native_windows_bars_sync(void)
{
    gw_bars_sync();
}

/* FORUM-63 (tests): the rule of the frames before Windows 10 forced on (1) or off (0), -1 the system's again */
void hw_native_windows_thick(int on)
{
    g_gw_thick_set = on < 0 ? -1 : (on != 0);
}

int hw_native_windows_title(void *hwnd, HwNativeTitle *out)
{
    int i;
    memset(out, 0, sizeof *out);
    for (i = 0; i < PNWIN_MAX; i++) {
        const GwSlot *s = &g_gw[i];
        if (!s->key.used || s->hwnd == NULL || s->hwnd != (HWND)hwnd) {
            continue;
        }
        out->hidden_text = s->text_hidden || s->compact;
        out->compact = s->compact;
        if (s->compact) {              /* NW-09b: the strip */
            if (!IsWindowVisible(s->hwnd) || s->cap <= 0) {
                return 0;
            }
            out->title = s->hwnd;
            out->cap = s->cap;
            out->bg = (uint32_t)s->sbg;
            out->close_state = s->close_down ? (s->close_in ? 2 : 0) : (s->close_hot ? 1 : 0);   /* as drawn */
        } else {
            if (s->title == NULL || !IsWindowVisible(s->title)) {
                return 0;
            }
            out->title = s->title;
        }
        out->l = s->tdrawn.left;
        out->t = s->tdrawn.top;
        out->r = s->tdrawn.right;
        out->b = s->tdrawn.bottom;
        out->active = s->tactive;
        out->color = (uint32_t)s->tcolor;
        out->opacity = s->topacity;
        out->text_w = s->text_w;
        return 1;
    }
    return 0;
}

int hw_native_windows_bars_theme(void)
{
    return g_gw_bars_theme;
}

void hw_native_windows_snap_stats(HwNativeSnapStats *out)
{
    *out = g_gw_snapst;
}

void hw_native_windows_track(uint16_t h16, int on, const int16_t r0[4], const int16_t cur[4])
{
    gw_track(h16, on, r0, cur);
}

/* NW-10: the panels' places, their civ64.cfg text and the panel counters (host_win32.h) */
void hw_native_windows_panels_get(HwNativePanelPlace out[2])
{
    int i;
    for (i = 0; i < 2; i++) {
        out[i].set = g_gw_panel[i].set;
        out[i].x = g_gw_panel[i].x;
        out[i].y = g_gw_panel[i].y;
        out[i].dock_r = g_gw_panel[i].dock_r;
        out[i].dock_b = g_gw_panel[i].dock_b;
    }
}

void hw_native_windows_panels_set(const HwNativePanelPlace in[2])
{
    int i;
    for (i = 0; i < 2; i++) {
        g_gw_panel[i].set = in != NULL && in[i].set;
        g_gw_panel[i].x = in != NULL ? in[i].x : 0;
        g_gw_panel[i].y = in != NULL ? in[i].y : 0;
        g_gw_panel[i].dock_r = in != NULL && in[i].dock_r;
        g_gw_panel[i].dock_b = in != NULL && in[i].dock_b;
    }
    if (g_gw_on && g_gw_panels && !g_gw_applying) {
        gw_relayout();
    }
}

/* "x,y,flags;x,y,flags" (World Map; Status), flags 1 docked right, 2 docked bottom, a part "-" unset; 0 when neither
 * is set (nothing to remember) */
int hw_native_windows_panels_text(wchar_t *out, int cap)
{
    int n = 0;
    int i;
    if (out == NULL || cap < 2 || (!g_gw_panel[0].set && !g_gw_panel[1].set)) {
        return 0;
    }
    out[0] = L'\0';
    for (i = 0; i < 2; i++) {
        const GwPanelPlace *p = &g_gw_panel[i];
        int k = p->set ? swprintf(out + n, (size_t)(cap - n), L"%ls%ld,%ld,%d", i ? L";" : L"", (long)p->x, (long)p->y,
                                  (p->dock_r ? 1 : 0) | (p->dock_b ? 2 : 0))
                       : swprintf(out + n, (size_t)(cap - n), L"%ls-", i ? L";" : L"");
        if (k < 0) {
            out[0] = L'\0';
            return 0;
        }
        n += k;
    }
    return 1;
}

int hw_native_windows_panels_parse(const wchar_t *v)
{
    HwNativePanelPlace p[2];
    int i;
    memset(p, 0, sizeof p);
    if (v == NULL) {
        return 0;
    }
    for (i = 0; i < 2; i++) {
        long x;
        long y;
        int f;
        int used = 0;
        if (v[0] == L'-') {
            used = 1;
        } else if (swscanf(v, L"%ld,%ld,%d%n", &x, &y, &f, &used) == 3 && used > 0 && f >= 0 && f <= 3 &&
                   x > -100000L && x < 100000L && y > -100000L && y < 100000L) {
            p[i].set = 1;
            p[i].x = (int32_t)x;
            p[i].y = (int32_t)y;
            p[i].dock_r = (f & 1) != 0;
            p[i].dock_b = (f & 2) != 0;
        } else {
            return 0;                  /* not understood: the default places */
        }
        v += used;
        if (i == 0) {
            if (*v != L';') {
                return 0;
            }
            v++;
        }
    }
    if (*v != L'\0') {
        return 0;
    }
    hw_native_windows_panels_set(p);
    return 1;
}

void hw_native_windows_panel_stats(HwNativePanelStats *out)
{
    int i;
    memset(out, 0, sizeof *out);
    out->panels = g_gw_panels;
    out->renders = g_gw_prenders;
    out->drag_on = g_gw_pdrag.on;
    out->moves = (uint32_t)g_gw_pdrag.moves;
    out->drops = (uint32_t)g_gw_pdrag.drops;
    out->cancels = (uint32_t)g_gw_pdrag.cancels;
    for (i = 0; i < 2; i++) {
        const GwSlot *s = gw_panel_slot(i == 0 ? PNWIN_PANEL_MAP : PNWIN_PANEL_STATUS);
        out->hwnd[i] = s != NULL ? s->hwnd : NULL;
    }
    out->native_panels = present_native_panels();
    out->panels_active = present_panels_active();
}

int hw_native_windows_outline(int32_t out[4], uint32_t *draws)
{
    *draws = g_gw_outline_draws;
    if (g_gw_outline == NULL || !IsWindowVisible(g_gw_outline) || IsRectEmpty(&g_gw_outline_r)) {
        return 0;
    }
    out[0] = g_gw_outline_r.left;
    out[1] = g_gw_outline_r.top;
    out[2] = g_gw_outline_r.right;
    out[3] = g_gw_outline_r.bottom;
    return 1;
}
