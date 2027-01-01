/*
 * host_options_mac.inc - the Options window of the macOS civ64 (the port of platform/win32/host_options.inc, Settings
 * v1.4), included by host_macos.m after its app menu, display model and Choose Files sections, whose static state and
 * commands it uses: the same functions as the app menu's items (command(), hm_display_choose_*, hm_choose_*_scale,
 * hm_graphics_choose, hm_audio_choose, hm_edition_choose, the Custom hooks g_custom), so every choice is saved the
 * same way.
 *
 * The look is the Windows dialog's (the locked dark palette of opt_theme, its metrics from opt_layout and
 * opt_draw_control, its symbols and platform logos from host_options_icons.inc as vector paths in
 * host_options_mac_art.inc): a bar of three tabs with their symbols (Display, Graphics, Audio; MODERN-60's order), the
 * page's heading, a scrolling page of rounded panels (Display: four panels two by two; Graphics: eight cards four by
 * two, the mods' panel, the game files' panel, the switch chord; Audio: the ten sources' rows, Custom's files), and a
 * fixed footer with the page's note, Retry save and Done.  One unit of the Windows layout (a pixel at 96 dpi) is
 * OPT_U points, so that its 16-unit text is the Mac's 13-point system font and the Display page fits a 13-inch
 * screen without scrolling; the page stacks its panels in one column and the cards two by two when the window is
 * narrow, as on Windows.
 *
 * The controls stay AppKit's: every button, radio button, checkbox, card, row and tab is an NSButton subclass
 * (CivOptButton) that draws its own face and keeps its target, action, state, title and enabled state, so the mouse,
 * Space, Return on Done and the key view loop are the standard ones; its cell (CivOptCell) tells accessibility the
 * standard role, title and value of what the face is (button, radio button, tab, checkbox, disclosure); a radio
 * group is one stop of the Tab key and the arrow keys move in it (the Windows dialog's groups); the filters are an
 * NSPopUpButton with a drawn face and its own menu; the mods are an NSTableView with drawn rows; texts are labels.
 * A standard macOS title bar (the traffic lights) in the dark appearance; the palette does not follow the system's
 * light or dark setting.  Increase Contrast (System Settings > Accessibility > Display) strengthens the borders and
 * the secondary text (opt_palette); nothing is translucent, so Reduce Transparency changes nothing.
 *
 * An application-modal panel ("Options…", Command+, in the app menu, the macOS place of preferences): the game paused
 * while it is open (PAU1, as the back end's boxes) and a close request meanwhile ignored (UX1).  Every page is
 * refreshed from the state after every action (opt_refresh), then laid out again (opt_layout).
 *
 * macOS differences: OS native windows are not built (hm_native_windows_row: HM_GW_ROW_NOT_BUILT), the row shown
 * disabled with "Not available on macOS"; a card without its files picks them through hm_edition_choose (GameData),
 * the restart notes kept for the run in this file (the Mac has no source-state query); the Custom card has no
 * built-in Modern entry; the switch chord's key caps are the Mac's (Shift + Command + Delete, the menu's own).
 *
 * Tests: CIV64_OPTIONS_SHOTS=<folder> renders the pages to PNG files without showing a window (the end of this file).
 */

enum { OPT_PAGE_DISPLAY = 0, OPT_PAGE_GRAPHICS = 1, OPT_PAGE_AUDIO = 2, OPT_PAGES = 3 };
enum {
    OPT_TAB = 1,                                /* the pages' tabs: OPT_TAB + OPT_PAGE_* */
    OPT_CARD = OPT_TAB + OPT_PAGES,             /* the 8 graphics cards: OPT_CARD + HM_GFX_*, then Custom */
    OPT_CARD_CUSTOM = OPT_CARD + HM_GFX_STYLES,
    OPT_MODS_ADD,
    OPT_MODS_REMOVE,
    OPT_MODS_USE,
    OPT_MODS_KIT,
    OPT_FILES,                                  /* the file locations' disclosure */
    OPT_WINDOWED,
    OPT_WINDOWLESS,
    OPT_SIMULATED,
    OPT_APPLE,
    OPT_NATIVE,
    OPT_NATIVE_MENU,
    OPT_INTEGER,
    OPT_FIT,
    OPT_ONE,
    OPT_POPUP,                                  /* MODERN-47: 1x..3x */
    OPT_TOOL = OPT_POPUP + 3,                   /* MODERN-56: 1x..3x */
    OPT_FILTER = OPT_TOOL + 3,                  /* FILTER-65: the filters' pop-up list (was Nearest and Sharp) */
    OPT_FILTER_SPARE,
    OPT_CRT,
    OPT_INTRO,
    OPT_GAME,
    OPT_WHEEL,
    OPT_AUDIO,                                  /* the ten audio sources (PAUDIO_* order) */
    OPT_MUSIC_BROWSE = OPT_AUDIO + PAUDIO_SOURCES,
    OPT_SOUNDS,                                 /* the 24 names' disclosure */
    OPT_RETRY,
    OPT_DONE,
    OPT_IDS
};
#define OPT_CARDS (HM_GFX_STYLES + 1)
#define OPT_ED_MUSIC 6                          /* mac_locate.h MAC_ED_MUSIC */
/* one unit of the Windows dialog's layout in points: its body text (16 units) is the 13-point system font */
#define OPT_U (13.0 / 16.0)
#define OU(n) ((CGFloat)(n) * OPT_U)
#define OPT_MODS_ROW 36                         /* a list row's height, units */
#define OPT_MODS_ROWS 4                         /* rows the list shows (it scrolls beyond) */
#define OPT_SOUND_COLUMN 240                    /* one name and its state in the fixed-pitch font, with the gap */
#define OPT_W 1026                              /* the window's content at first, units (the Windows dialog's client) */
#define OPT_H 1002
#define OPT_MIN_W 600                           /* and at least (its WM_GETMINMAXINFO) */
#define OPT_MIN_H 400

#include "host_options_mac_art.inc"

/* a control's face, a text's font, a radio group (the arrow keys move in it; one stop of the Tab key) */
enum { OK_BUTTON, OK_RADIO, OK_CHECK, OK_CARD, OK_AUDIO, OK_TAB, OK_DISCLOSE };
enum { OF_BODY, OF_SECTION, OF_HEADING, OF_NAME, OF_SMALL, OF_MONO, OF_LABEL };
enum { OG_NONE, OG_CARDS, OG_STYLE, OG_SUBTYPE, OG_SCALING, OG_AUDIO, OG_POPUP, OG_TOOL, OG_TABS };
enum { OV_CONTENT, OV_PAGE, OV_TABS, OV_SYMBOL, OV_PATH, OV_KEYS };
enum { OT_LEFT = 0, OT_CENTER = 1, OT_RIGHT = 2, OT_WRAP = 4, OT_VCENTER = 8 };
enum { OC_MUTED, OC_ACCENT, OC_TEXT };

static const char *const g_opt_page_names[OPT_PAGES] = {"Display", "Graphics", "Audio"};
static const char *const g_opt_headings[OPT_PAGES] = {"Display settings", "Graphics style", "Music & sound effects"};
static const char *const g_opt_descriptions[OPT_PAGES] = {"Choose how Civilization fits your screen.",
                                                          "Choose how Civilization looks.",
                                                          "Choose how Civilization sounds."};
static const char *const g_opt_card_names[OPT_CARDS] = {"Windows", "DOS VGA", "DOS EGA", "Amiga", "Atari ST",
                                                        "PC-98", "SNES", "Custom"};
/* a card's logo (OPT_LOGO_*; -2: the picture symbol, Custom) and an audio row's (-1: the music folder, Custom) */
static const int g_opt_card_logos[OPT_CARDS] = {OPT_LOGO_WINDOWS, OPT_LOGO_DOS, OPT_LOGO_DOS, OPT_LOGO_AMIGA,
                                                OPT_LOGO_ATARI, OPT_LOGO_PC98, OPT_LOGO_SNES, -2};
static const int g_opt_audio_logos[PAUDIO_SOURCES] = {OPT_LOGO_WINDOWS, OPT_LOGO_DOS, OPT_LOGO_DOS, OPT_LOGO_DOS,
                                                      OPT_LOGO_DOS, OPT_LOGO_AMIGA, OPT_LOGO_ATARI, OPT_LOGO_SNES,
                                                      OPT_LOGO_PC98, -1};
/* a style's edition (mac_locate.h MAC_ED_*: Windows, DOS, Amiga, Atari ST, PC-98, SNES) */
static const int g_opt_card_edition[HM_GFX_STYLES] = {0, 1, 1, 2, 3, 4, 5};
static const char *const g_opt_edition_names[HM_EDITIONS - 1] = {"Windows", "DOS", "Amiga", "Atari ST", "PC-98",
                                                                 "SNES"};
static const char *const g_opt_audio_names[PAUDIO_SOURCES] = {
    "Windows", "DOS IBM Sounds", "DOS Tandy sounds", "DOS AdLib/Sound Blaster", "DOS Roland MT-32 MIDI board",
    "Amiga", "Atari ST", "SNES", "NEC PC-98", "Custom"};
/* the switch chord as the app menu has it (Switch Graphics: Shift+Command+Delete); the Windows chord with the
 * Control key works in the game's window too */
static const char *const g_opt_chord[3] = {"Shift", "Command", "Delete"};
static const char g_opt_chord_also[] = "or Control + Shift + Delete";
static const char g_opt_file_help[] =
    "Click a graphics card that shows \xE2\x80\x9C" "Choose files\xE2\x80\xA6\xE2\x80\x9D to pick that version's game "
    "files. civ64 copies the files it needs into the GameData folder as one archive per version (Civ-Windows.zip, "
    "Civ-DOS.zip, Civ-Amiga.zip, Civ-AtariST.zip, Civ-PC98.zip, Civ-SNES.zip) and uses them from there; your files "
    "are not changed. Windows: civ.exe or a ZIP. DOS: CIV.EXE or a ZIP. Amiga: the game file or a ZIP. Atari ST: "
    "GAME.PRG or a ZIP. PC-98: YSOUND.CVL or a ZIP of its files (YSOUND.CVL alone: its sounds only). SNES: the "
    "cartridge image (.sfc, .smc) or a ZIP.";
static const char g_opt_mods_help[] =
    "The Custom card shows the mod marked Selected: a Modern pack at once, a CivWin or CivDOS mod after a restart. "
    "Add a Modern pack (its ZIP, or its manifest.json; Modern graphics are a pack you download) or a CivWin or CivDOS "
    "tileset mod (its ZIP, or any file in its folder); it is copied into GameData as one archive. Create mod kit "
    "writes a page for making your own Modern pack: every picture it can replace, and a check of your pack.";

@class CivOptView;

/* the window's parts (strong references while it is open; released at its end) */
static NSPanel *g_opt_panel;
static id g_opt_ctl;                            /* the controls' target, delegate and data source */
static CivOptView *g_opt_content, *g_opt_tabbar, *g_opt_doc[OPT_PAGES];
static NSScrollView *g_opt_sv[OPT_PAGES];
static NSButton *g_opt_btn[OPT_IDS];
static NSMutableArray<NSView *> *g_opt_keyloop; /* the Tab key's order */
static NSMutableArray<NSTextField *> *g_opt_labels;   /* every text, its colour (OC_*) in its tag */
static NSTextField *g_opt_title[OPT_PAGES], *g_opt_desc[OPT_PAGES], *g_opt_ptitle[4];
static NSTextField *g_opt_native_status, *g_opt_popup_title, *g_opt_tool_title, *g_opt_scale_note;
static NSTextField *g_opt_filter_help;          /* FILTER-65: the chosen filter's note */
static NSTextField *g_opt_mods_title, *g_opt_mods_help_text, *g_opt_mods_note, *g_opt_file_help_text, *g_opt_restart;
static NSTextField *g_opt_custom_title, *g_opt_custom_help, *g_opt_music_path, *g_opt_fallback, *g_opt_custom_restart;
static NSTextField *g_opt_names, *g_opt_footer;
static CivOptView *g_opt_scale_icon, *g_opt_restart_icon, *g_opt_footer_icon, *g_opt_path, *g_opt_keys;
static NSTableView *g_opt_table;
static NSScrollView *g_opt_table_sv;
/* kept for the run: the disclosures, the list's highlighted entry, the editions whose files were chosen (they apply
 * after a restart) */
static int g_opt_expanded = 1;
static int g_opt_sounds_expanded;
static int g_opt_cursor = -1;
static int g_opt_restart_ed[HM_EDITIONS];
static int g_opt_picking;                       /* a file choice is open: no command meanwhile (GAMEDATA-61 fix) */
static int g_opt_busy;                          /* a refresh sets the controls: their actions are not the player's */
static int g_opt_page;                          /* the page shown (OPT_PAGE_*) */
static int g_opt_laying;                        /* opt_layout runs (a frame it sets asks for it again) */
static int g_opt_card_cols = 4;                 /* the cards' columns now (4, or 2 in a narrow window) */
static int g_opt_sound_columns = 3;             /* the 24 names' columns now */
static CGFloat g_opt_grid = 2.0;                /* device pixels a point: frames lie on whole pixels */
static int g_opt_contrast;                      /* Increase Contrast, as the palette was made */
static int g_opt_shot_contrast;                 /* the renders: the Increase Contrast palette asked for */
static int g_opt_shot_keys;                     /* the renders' walk=: the Tab key stops at every control, as with the
                                                 * system's keyboard navigation on */
static NSColor *g_oc_bg, *g_oc_panel, *g_oc_raised, *g_oc_edge, *g_oc_fg, *g_oc_muted, *g_oc_accent, *g_oc_selected;
static NSColor *g_oc_accent_text;
static uint32_t g_oc_fg_rgb, g_oc_muted_rgb;    /* the logos' inks */

static void opt_refresh(void);
static void opt_layout(void);
static void opt_command(int id);
static int opt_card_needs_files(int s);
static void opt_sound_list(void);

static NSString *opt_s(const char *s)
{
    return from_utf8(s != NULL ? s : "");
}

/* ---- the palette, the fonts and the units ---- */
static NSColor *opt_rgb(int r, int g, int b)
{
    return [NSColor colorWithSRGBRed:r / 255.0 green:g / 255.0 blue:b / 255.0 alpha:1.0];
}

/* the Windows dialog's locked dark palette (opt_theme: the About box's neutral greys, Windows' accent on dark),
 * whatever the system's appearance.  Increase Contrast: the borders and the secondary text nearer to the text colour
 * (the Windows dialog takes the system's high-contrast colours there; the Mac has no such palette) */
static void opt_palette(void)
{
    g_opt_contrast = NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast || g_opt_shot_contrast;
    g_oc_bg = opt_rgb(32, 32, 32);
    g_oc_panel = opt_rgb(43, 43, 43);
    g_oc_raised = opt_rgb(55, 55, 55);
    g_oc_edge = g_opt_contrast ? opt_rgb(150, 150, 150) : opt_rgb(72, 72, 72);
    g_oc_fg = opt_rgb(255, 255, 255);
    g_oc_muted = g_opt_contrast ? opt_rgb(232, 232, 232) : opt_rgb(197, 197, 197);
    g_oc_accent = g_opt_contrast ? opt_rgb(120, 212, 255) : opt_rgb(76, 194, 255);
    g_oc_selected = opt_rgb(61, 61, 61);
    g_oc_accent_text = opt_rgb(0, 0, 0);
    g_oc_fg_rgb = OPT_ART_RGB(255, 255, 255);
    g_oc_muted_rgb = g_opt_contrast ? OPT_ART_RGB(232, 232, 232) : OPT_ART_RGB(197, 197, 197);
}

static NSColor *opt_tint(int tint)
{
    return tint == OC_ACCENT ? g_oc_accent : tint == OC_TEXT ? g_oc_fg : g_oc_muted;
}

/* opt_fonts' sizes in units; the headings, names and selected labels semibold */
static NSFont *opt_font(int font)
{
    static const CGFloat size[] = {16, 24, 20, 18, 15, 14, 16};
    CGFloat pt = OU(size[font]);
    if (font == OF_MONO) {
        return [NSFont monospacedSystemFontOfSize:pt weight:NSFontWeightRegular];
    }
    return [NSFont systemFontOfSize:pt
                             weight:font == OF_BODY || font == OF_SMALL ? NSFontWeightRegular : NSFontWeightSemibold];
}

/* n units in points, on a whole device pixel */
static CGFloat opt_u(CGFloat n)
{
    return floor(n * OPT_U * g_opt_grid + 0.5) / g_opt_grid;
}

static NSRect opt_r(CGFloat x, CGFloat y, CGFloat w, CGFloat h)
{
    CGFloat x0 = opt_u(x), y0 = opt_u(y);
    return NSMakeRect(x0, y0, opt_u(x + w) - x0, opt_u(y + h) - y0);
}

/* ---- drawing (host_options.inc opt_round, opt_text, opt_indicator, opt_badge, opt_logo_draw) ---- */
/* a rounded rectangle whose border lies inside r */
static void opt_round(NSRect r, NSColor *fill, NSColor *edge, CGFloat radius, CGFloat stroke)
{
    NSBezierPath *p;
    CGFloat in = stroke / 2.0;
    if (r.size.width <= stroke || r.size.height <= stroke) {
        return;
    }
    radius = radius > in ? radius - in : 0.0;
    p = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, in, in) xRadius:radius yRadius:radius];
    if (fill != nil) {
        [fill setFill];
        [p fill];
    }
    if (edge != nil) {
        [edge setStroke];
        p.lineWidth = stroke;
        [p stroke];
    }
}

static void opt_fill(NSRect r, NSColor *color)
{
    [color setFill];
    NSRectFill(r);
}

static NSDictionary *opt_text_attributes(int font, NSColor *color, int flags)
{
    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    ps.alignment = (flags & 3) == OT_CENTER  ? NSTextAlignmentCenter
                   : (flags & 3) == OT_RIGHT ? NSTextAlignmentRight
                                             : NSTextAlignmentLeft;
    ps.lineBreakMode = (flags & OT_WRAP) ? NSLineBreakByWordWrapping : NSLineBreakByTruncatingTail;
    return @{NSFontAttributeName : opt_font(font), NSForegroundColorAttributeName : color,
             NSParagraphStyleAttributeName : ps};
}

static NSSize opt_text_size(NSString *s, int font, CGFloat width, int flags)
{
    NSRect b = [s boundingRectWithSize:NSMakeSize(width, 100000.0)
                               options:NSStringDrawingUsesLineFragmentOrigin
                            attributes:opt_text_attributes(font, g_oc_fg, flags & OT_WRAP)];
    return NSMakeSize(ceil(b.size.width), ceil(b.size.height));
}

/* s in r (a flipped view): one line cut with an ellipsis, or wrapped (OT_WRAP); OT_VCENTER centres it in r */
static void opt_draw_text(NSString *s, NSRect r, int font, NSColor *color, int flags)
{
    NSDictionary *a = opt_text_attributes(font, color, flags);
    if (s.length == 0 || r.size.width < 1.0) {
        return;
    }
    if (flags & OT_VCENTER) {
        NSRect b = [s boundingRectWithSize:NSMakeSize(r.size.width, 100000.0)
                                   options:NSStringDrawingUsesLineFragmentOrigin
                                attributes:a];
        /* one line is centred on a lower rectangle too (its descenders are not cut: the system font's line is
         * higher than the Windows dialog's for one size) */
        if (b.size.height < r.size.height || !(flags & OT_WRAP)) {
            r.origin.y += floor((r.size.height - b.size.height) / 2.0 * g_opt_grid) / g_opt_grid;
            r.size.height = ceil(b.size.height);
        }
    }
    [s drawWithRect:r
            options:NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingTruncatesLastVisibleLine
         attributes:a];
}

/* the radio or check mark whose 20-unit square has its corner at (x, y): the accent when on, else muted */
static void opt_indicator(CGFloat x, CGFloat y, BOOL checked, BOOL square, BOOL enabled)
{
    int kind = square ? (checked ? OPT_SYM_CHECKBOX_ON : OPT_SYM_CHECKBOX_OFF)
                      : (checked ? OPT_SYM_RADIO_ON : OPT_SYM_RADIO_OFF);
    opt_art_symbol(kind, NSMakeRect(x - OU(2), y - OU(2), OU(24), OU(24)),
                   enabled && checked ? g_oc_accent : g_oc_muted);
}

static void opt_badge(NSRect r)
{
    opt_round(r, g_opt_contrast ? g_oc_selected : g_oc_edge, g_oc_edge, OU(5), 1.0);
    opt_draw_text(@"Selected", r, OF_SMALL, g_oc_fg, OT_CENTER | OT_VCENTER);
}

/* kind: a platform (OPT_LOGO_*), -1 the Custom music folder, -2 the picture symbol (the Custom card).  The logo keeps
 * its proportions centred in area; an unavailable choice draws it grey and faded */
static void opt_logo(int kind, NSRect area, BOOL enabled)
{
    if (kind < 0) {
        CGFloat d = OU(kind == -2 ? 24 : 20);
        NSRect r = NSMakeRect(NSMidX(area) - d, NSMidY(area) - d, 2.0 * d, 2.0 * d);
        opt_art_symbol(kind == -2 ? OPT_SYM_IMAGE : OPT_SYM_MUSIC_FOLDER, r,
                       kind == -2 && !enabled ? g_oc_muted : g_oc_fg);
        return;
    }
    opt_art_logo(kind, area, enabled ? g_oc_fg_rgb : g_oc_muted_rgb, !enabled, OPT_U);
}

/* the outline of the control the keyboard is on */
static void opt_focus(NSRect r, CGFloat inset)
{
    opt_round(NSInsetRect(r, inset, inset), nil, g_oc_accent, OU(5), 1.5);
}

/* ---- the views ---- */
/* a drawn view, y down: the window's content (the footer's rule), a page (its panels, the mods list's frame, the
 * Filter panel's rule), the tab bar, a symbol, the path field, the switch chord's row */
@interface CivOptView : NSView {
  @public
    int kind;
    int symbol, tint;                           /* OV_SYMBOL: OPT_SYM_*, OC_* */
    NSRect panels[4];                           /* OV_PAGE */
    int panel_count;
    NSRect list;                                /* OV_PAGE: the mods list's frame; empty: none */
    NSRect rule;                                /* OV_PAGE, OV_CONTENT: a one-point rule; empty: none */
}
@end

/* a button that draws its own face (opt_draw_button) and stays an NSButton in everything else */
@interface CivOptButton : NSButton {
  @public
    int kind;                                   /* OK_* */
    int group;                                  /* OG_* */
    int logo;                                   /* a card's or an audio row's */
    BOOL hot;                                   /* the mouse is over it */
    NSString *status;                           /* a card's or an audio row's second text */
    NSTrackingArea *area;
}
@end

/* the cell draws nothing: the view does */
@interface CivOptCell : NSButtonCell
@end
@implementation CivOptCell
- (void)drawWithFrame:(NSRect)frame inView:(NSView *)view
{
    (void)frame;
    (void)view;
}
- (void)drawFocusRingMaskWithFrame:(NSRect)frame inView:(NSView *)view
{
    (void)frame;
    (void)view;
}
/* accessibility (a control's element is its cell): the standard role of what each face is, a tab's subrole, a card
 * and an audio row with their second text, 1 for what is chosen, checked or open */
- (CivOptButton *)face
{
    NSView *v = self.controlView;
    return [v isKindOfClass:[CivOptButton class]] ? (CivOptButton *)v : nil;
}
- (NSAccessibilityRole)accessibilityRole
{
    CivOptButton *b = [self face];
    int kind = b != nil ? b->kind : OK_BUTTON;
    return kind == OK_CHECK      ? NSAccessibilityCheckBoxRole
           : kind == OK_DISCLOSE ? NSAccessibilityDisclosureTriangleRole
           : kind == OK_BUTTON   ? NSAccessibilityButtonRole
                                 : NSAccessibilityRadioButtonRole;
}
- (NSAccessibilitySubrole)accessibilitySubrole
{
    CivOptButton *b = [self face];
    return b != nil && b->kind == OK_TAB ? NSAccessibilityTabButtonSubrole : nil;
}
- (NSString *)accessibilityTitle
{
    CivOptButton *b = [self face];
    if (b != nil && (b->kind == OK_CARD || b->kind == OK_AUDIO) && b->status.length > 0) {
        return [NSString stringWithFormat:@"%@, %@", self.title, b->status];
    }
    return self.title;
}
- (id)accessibilityValue
{
    CivOptButton *b = [self face];
    if (b == nil || b->kind == OK_BUTTON) {
        return nil;
    }
    if (b->kind == OK_DISCLOSE) {
        return @(b.tag == OPT_SOUNDS ? g_opt_sounds_expanded != 0 : g_opt_expanded != 0);
    }
    return @(self.state == NSControlStateValueOn ? 1 : 0);
}
@end

static CivOptButton *opt_btn(int id)
{
    NSButton *b = id > 0 && id < OPT_IDS ? g_opt_btn[id] : nil;
    return [b isKindOfClass:[CivOptButton class]] ? (CivOptButton *)b : nil;
}

static BOOL opt_reachable(CivOptButton *b)
{
    return b != nil && b.enabled && !b.hiddenOrHasHiddenAncestor;
}

/* a group's stop of the Tab key: its checked member, else its first that can be chosen */
static CivOptButton *opt_group_stop(int group)
{
    CivOptButton *first = nil;
    int id;
    for (id = 1; id < OPT_IDS; id++) {
        CivOptButton *b = opt_btn(id);
        if (b == nil || b->group != group || !opt_reachable(b)) {
            continue;
        }
        if (b.state == NSControlStateValueOn) {
            return b;
        }
        if (first == nil) {
            first = b;
        }
    }
    return first;
}

/* an arrow key in a group: the next member that can be chosen gets the keyboard and is chosen, as a radio group's; a
 * card that would open a file choice (no files yet; Custom) only gets the keyboard, Space chooses it (the Windows
 * dialog's GAMEDATA-61 fix: no file choice from the focus alone) */
static BOOL opt_group_move(CivOptButton *from, int step)
{
    int id = (int)from.tag, n;
    for (n = 0; n < OPT_IDS; n++) {
        CivOptButton *b;
        id += step;
        if (id < 1 || id >= OPT_IDS) {
            if (step != 1 && step != -1) {
                return NO;                     /* a row up or down in the cards: no wrap */
            }
            id = id < 1 ? OPT_IDS - 1 : 1;
        }
        b = opt_btn(id);
        if (b == from) {
            return NO;
        }
        if (b == nil || b->group != from->group || !opt_reachable(b)) {
            if (step != 1 && step != -1) {
                return NO;
            }
            continue;
        }
        [from.window makeFirstResponder:b];
        if (b->group != OG_CARDS || (id != OPT_CARD_CUSTOM && !opt_card_needs_files(id - OPT_CARD))) {
            [b performClick:nil];
        }
        return YES;
    }
    return NO;
}

static void opt_draw_tab(CivOptButton *c, NSRect r, BOOL active, BOOL focus)
{
    static const int symbols[OPT_PAGES] = {OPT_SYM_MONITOR, OPT_SYM_IMAGE, OPT_SYM_SPEAKER};
    int page = (int)c.tag - OPT_TAB, font = active ? OF_LABEL : OF_BODY;
    NSColor *ink = active ? g_oc_fg : g_oc_muted;
    CGFloat icon = OU(22), gap = OU(12), left;
    NSSize size = opt_text_size(c.title, font, 10000.0, 0);
    if (active) {
        NSRect bar = r;
        [NSGraphicsContext saveGraphicsState];
        [[NSBezierPath bezierPathWithRoundedRect:r xRadius:OU(7) yRadius:OU(7)] addClip];
        opt_fill(r, g_oc_selected);
        bar.origin.y = NSMaxY(r) - OU(4);
        bar.size.height = OU(4);
        opt_fill(bar, g_oc_accent);
        [NSGraphicsContext restoreGraphicsState];
    } else if (c->hot) {
        opt_round(r, g_oc_raised, nil, OU(7), 1.0);
    }
    left = floor(r.origin.x + (r.size.width - icon - gap - size.width) / 2.0);
    opt_art_symbol(symbols[page < 0 || page >= OPT_PAGES ? 0 : page],
                   NSMakeRect(left, floor(r.origin.y + (r.size.height - icon) / 2.0), icon, icon), ink);
    opt_draw_text(c.title, NSMakeRect(left + icon + gap, r.origin.y, size.width + 2.0, r.size.height), font, ink,
                  OT_VCENTER);
    if (focus) {
        opt_focus(r, OU(3));
    }
}

/* host_options.inc opt_draw_control: a control's face in its bounds */
static void opt_draw_button(CivOptButton *c)
{
    NSRect r = c.bounds, text, icon;
    BOOL enabled = c.enabled, checked = c.state == NSControlStateValueOn, pressed = c.highlighted;
    BOOL focus = c.window.firstResponder == c;
    CGFloat pad = OU(12);
    switch (c->kind) {
    case OK_TAB:
        opt_draw_tab(c, r, checked, focus);
        return;
    case OK_CARD: {
        NSRect status, badge;
        CGFloat inset;
        r = NSInsetRect(r, 1.0, 1.0);
        opt_round(r, checked ? g_oc_selected : g_oc_panel, checked ? g_oc_accent : c->hot ? g_oc_muted : g_oc_edge,
                  OU(12), 1.0);
        inset = r.size.width / 5.0;
        icon = NSMakeRect(r.origin.x + inset - OU(10), r.origin.y + OU(16), OU(96), OU(56));
        opt_logo(c->logo, icon, enabled);
        opt_indicator(NSMaxX(r) - OU(32), r.origin.y + OU(12), checked, NO, enabled);
        text = NSMakeRect(r.origin.x + inset, r.origin.y + OU(84), r.size.width - inset - pad, OU(26));
        opt_draw_text(c.title, text, OF_NAME, g_oc_fg, OT_VCENTER);
        status = NSMakeRect(text.origin.x, r.origin.y + OU(110), text.size.width, r.size.height - OU(117));
        badge = NSMakeRect(NSMaxX(r) - OU(82), NSMaxY(r) - OU(30), OU(72), OU(23));
        if (checked) {
            status.size.width = badge.origin.x - OU(6) - status.origin.x;   /* a longer status ends before the badge */
        }
        opt_draw_text(c->status, status, OF_SMALL, g_oc_muted, OT_VCENTER);
        if (checked) {
            opt_badge(badge);
        }
        break;
    }
    case OK_AUDIO: {
        BOOL narrow = r.size.width < OU(630);
        NSRect status;
        if (checked) {
            opt_round(NSInsetRect(r, 1.0, 1.0), g_oc_selected, g_oc_accent, OU(8), 1.0);
        } else {
            opt_fill(r, c->hot && enabled ? g_oc_raised : g_oc_panel);
            opt_fill(NSMakeRect(r.origin.x, NSMaxY(r) - 1.0, r.size.width, 1.0), g_oc_edge);
        }
        opt_indicator(r.origin.x + OU(16), r.origin.y + (r.size.height - OU(20)) / 2.0, checked, NO, enabled);
        icon = NSMakeRect(r.origin.x + OU(58), r.origin.y + OU(8), OU(48), r.size.height - OU(16));
        opt_logo(c->logo, icon, enabled);
        text = NSMakeRect(r.origin.x + OU(126), r.origin.y + OU(narrow ? 4 : 6),
                          r.size.width - OU(126) - OU(narrow ? 12 : 174), r.size.height - OU(narrow ? 30 : 12));
        opt_draw_text(c.title, text, checked ? OF_LABEL : OF_BODY, enabled ? g_oc_fg : g_oc_muted,
                      OT_WRAP | OT_VCENTER);
        status = narrow ? NSMakeRect(text.origin.x, NSMaxY(r) - OU(27), r.size.width - OU(126) - pad, OU(21))
                        : NSMakeRect(NSMaxX(r) - OU(168), r.origin.y + OU(10), OU(168) - pad, r.size.height - OU(20));
        if (checked) {
            if (!narrow) {
                status.origin.x = NSMaxX(status) - OU(76);
            }
            status.size.width = OU(76);
            opt_badge(status);
        } else {
            opt_draw_text(c->status, status, OF_SMALL, g_oc_muted, (narrow ? OT_LEFT : OT_RIGHT) | OT_VCENTER);
        }
        break;
    }
    case OK_RADIO:
    case OK_CHECK: {
        /* the chosen play style and scaling are raised rows; the subtypes and the scales under them are not */
        BOOL selected = checked && enabled && c->kind == OK_RADIO && (c->group == OG_STYLE || c->group == OG_SCALING);
        if (selected) {
            opt_round(NSInsetRect(r, 1.0, 1.0), g_oc_selected, g_oc_accent, OU(8), 1.0);
        }
        opt_indicator(r.origin.x + OU(12), r.origin.y + (r.size.height - OU(20)) / 2.0, checked, c->kind == OK_CHECK,
                      enabled);
        text = NSMakeRect(r.origin.x + OU(46), r.origin.y + OU(3), r.size.width - OU(54), r.size.height - OU(6));
        opt_draw_text(c.title, text, selected ? OF_LABEL : OF_BODY, enabled ? g_oc_fg : g_oc_muted,
                      OT_WRAP | OT_VCENTER);
        break;
    }
    case OK_DISCLOSE: {
        BOOL open = c.tag == OPT_SOUNDS ? g_opt_sounds_expanded != 0 : g_opt_expanded != 0;
        text = NSMakeRect(r.origin.x + pad, r.origin.y, r.size.width - 2.0 * pad - OU(24), r.size.height);
        opt_draw_text(c.title, text, OF_NAME, g_oc_fg, OT_VCENTER);
        opt_art_symbol(open ? OPT_SYM_CHEVRON_UP : OPT_SYM_CHEVRON_DOWN,
                       NSMakeRect(NSMaxX(r) - OU(32), r.origin.y + OU(12), OU(20), OU(20)), g_oc_fg);
        break;
    }
    default: {
        BOOL primary = c.tag == OPT_DONE;
        NSColor *fill = primary ? (pressed ? [g_oc_accent blendedColorWithFraction:0.2 ofColor:g_oc_accent_text]
                                           : g_oc_accent)
                                : pressed ? g_oc_selected : g_oc_raised;
        opt_round(NSInsetRect(r, 1.0, 1.0), fill, primary ? fill : c->hot && enabled ? g_oc_muted : g_oc_edge, OU(8),
                  1.0);
        text = NSMakeRect(r.origin.x + pad, r.origin.y, r.size.width - 2.0 * pad, r.size.height);
        opt_draw_text(c.title, text, primary ? OF_NAME : OF_BODY,
                      primary ? g_oc_accent_text : enabled ? g_oc_fg : [g_oc_muted colorWithAlphaComponent:0.55],
                      OT_CENTER | OT_VCENTER);
        break;
    }
    }
    if (focus) {
        opt_focus(c.bounds, OU(4));
    }
}

@implementation CivOptButton
- (BOOL)wantsUpdateLayer
{
    return NO;
}
- (BOOL)isOpaque
{
    return NO;
}
- (void)drawRect:(NSRect)dirty
{
    (void)dirty;
    opt_draw_button(self);
}
- (BOOL)acceptsFirstMouse:(NSEvent *)e
{
    (void)e;
    return YES;
}
- (void)updateTrackingAreas
{
    [super updateTrackingAreas];
    if (area != nil) {
        [self removeTrackingArea:area];
    }
    area = [[NSTrackingArea alloc] initWithRect:NSZeroRect
                                        options:NSTrackingMouseEnteredAndExited | NSTrackingActiveInKeyWindow |
                                                NSTrackingInVisibleRect
                                          owner:self
                                       userInfo:nil];
    [self addTrackingArea:area];
}
- (void)mouseEntered:(NSEvent *)e
{
    [super mouseEntered:e];
    hot = YES;
    self.needsDisplay = YES;
}
- (void)mouseExited:(NSEvent *)e
{
    [super mouseExited:e];
    hot = NO;
    self.needsDisplay = YES;
}
/* one stop of the Tab key a group */
- (BOOL)canBecomeKeyView
{
    BOOL can = g_opt_shot_keys ? self.enabled && !self.hiddenOrHasHiddenAncestor : [super canBecomeKeyView];
    return can && (group == OG_NONE || opt_group_stop(group) == self);
}
- (BOOL)becomeFirstResponder
{
    BOOL ok = [super becomeFirstResponder];
    if (ok) {
        [self scrollRectToVisible:NSInsetRect(self.bounds, 0.0, -OU(8))];
        self.needsDisplay = YES;
    }
    return ok;
}
- (BOOL)resignFirstResponder
{
    BOOL ok = [super resignFirstResponder];
    self.needsDisplay = YES;
    return ok;
}
- (void)keyDown:(NSEvent *)e
{
    NSString *s = e.charactersIgnoringModifiers;
    unichar k = s.length > 0 ? [s characterAtIndex:0] : 0;
    int step = k == NSLeftArrowFunctionKey ? -1 : k == NSRightArrowFunctionKey ? 1 : 0;
    if (k == NSUpArrowFunctionKey || k == NSDownArrowFunctionKey) {
        /* the cards: a row up or down where there is one, else the neighbour */
        step = k == NSUpArrowFunctionKey ? -1 : 1;
        if (group == OG_CARDS && opt_group_move(self, step * g_opt_card_cols)) {
            return;
        }
    }
    if (step != 0 && group != OG_NONE) {
        (void)opt_group_move(self, step);
        return;
    }
    if (k == ' ') {
        [self performClick:nil];
        return;
    }
    [super keyDown:e];
}
@end

/* FILTER-65: the filters' pop-up list with the Windows dialog's face (opt_filter_face); the menu is AppKit's */
@interface CivOptPopUp : NSPopUpButton
@end
@implementation CivOptPopUp
- (BOOL)wantsUpdateLayer
{
    return NO;
}
- (void)drawRect:(NSRect)dirty
{
    NSRect r = self.bounds;
    BOOL focus = self.window.firstResponder == self;
    int row = (int)self.indexOfSelectedItem;
    NSColor *ink = self.enabled ? g_oc_fg : g_oc_muted;
    NSBezierPath *v = [NSBezierPath bezierPath];
    CGFloat cx = NSMaxX(r) - OU(20), cy = NSMidY(r), a = OU(5);
    (void)dirty;
    opt_round(r, g_oc_raised, focus ? g_oc_accent : g_oc_edge, OU(6), focus ? 1.5 : 1.0);
    opt_draw_text(self.titleOfSelectedItem != nil ? self.titleOfSelectedItem : @"",
                  NSMakeRect(r.origin.x + OU(12), r.origin.y, r.size.width - OU(48), r.size.height), OF_BODY,
                  self.enabled && row >= 0 && row < 4 && filter_ok(row) ? g_oc_fg : g_oc_muted, OT_VCENTER);
    [v moveToPoint:NSMakePoint(cx - a, cy - a / 2.0)];
    [v lineToPoint:NSMakePoint(cx, cy + a / 2.0)];
    [v lineToPoint:NSMakePoint(cx + a, cy - a / 2.0)];
    v.lineWidth = OU(2);
    v.lineCapStyle = NSLineCapStyleRound;
    v.lineJoinStyle = NSLineJoinStyleRound;
    [ink setStroke];
    [v stroke];
}
- (BOOL)canBecomeKeyView
{
    return g_opt_shot_keys ? self.enabled && !self.hiddenOrHasHiddenAncestor : [super canBecomeKeyView];
}
- (BOOL)becomeFirstResponder
{
    BOOL ok = [super becomeFirstResponder];
    if (ok) {
        [self scrollRectToVisible:NSInsetRect(self.bounds, 0.0, -OU(8))];
        self.needsDisplay = YES;
    }
    return ok;
}
- (BOOL)resignFirstResponder
{
    BOOL ok = [super resignFirstResponder];
    self.needsDisplay = YES;
    return ok;
}
@end

@implementation CivOptView
- (BOOL)isFlipped
{
    return YES;
}
- (void)setFrameSize:(NSSize)size
{
    [super setFrameSize:size];
    if (kind == OV_CONTENT) {
        opt_layout();                          /* the window resized */
    }
}
- (void)drawRect:(NSRect)dirty
{
    NSRect b = self.bounds;
    int i;
    switch (kind) {
    case OV_CONTENT:
        opt_fill(dirty, g_oc_bg);
        if (!NSIsEmptyRect(rule)) {
            opt_fill(rule, g_oc_edge);
        }
        break;
    case OV_PAGE:
        opt_fill(dirty, g_oc_bg);
        for (i = 0; i < panel_count; i++) {
            opt_round(panels[i], g_oc_panel, g_oc_edge, OU(12), 1.0);
        }
        if (!NSIsEmptyRect(list)) {
            /* the keyboard on the list: its frame in the accent, as a control's outline */
            BOOL focus = g_opt_table != nil && self.window.firstResponder == g_opt_table;
            opt_round(list, g_oc_panel, focus ? g_oc_accent : g_oc_edge, OU(6), focus ? 1.5 : 1.0);
        }
        if (!NSIsEmptyRect(rule)) {
            opt_fill(rule, g_oc_edge);
        }
        break;
    case OV_TABS:
        opt_round(b, g_oc_panel, g_oc_edge, OU(8), 1.0);
        break;
    case OV_SYMBOL:
        opt_art_symbol(symbol, b, opt_tint(tint));
        break;
    case OV_PATH:
        /* the path field: its frame and the folder */
        opt_round(NSInsetRect(b, 1.0, 1.0), g_oc_panel, g_oc_muted, OU(5), 1.0);
        opt_art_symbol(OPT_SYM_FOLDER, NSMakeRect(OU(5), floor((b.size.height - OU(24)) / 2.0), OU(24), OU(24)),
                       g_oc_muted);
        break;
    case OV_KEYS: {
        /* "Switch styles during play" and the chord's key caps; in a narrow window the caps go below the text */
        BOOL narrow = b.size.width < OU(630);
        CGFloat x = OU(narrow ? 36 : 274), top = OU(narrow ? 32 : 3), h = OU(34);
        opt_art_symbol(OPT_SYM_KEYBOARD, NSMakeRect(0.0, narrow ? 0.0 : floor((b.size.height - OU(26)) / 2.0), OU(26),
                                                    OU(26)),
                       g_oc_muted);
        opt_draw_text(@"Switch styles during play", NSMakeRect(OU(36), 0.0, OU(230), narrow ? OU(26) : b.size.height),
                      OF_BODY, g_oc_fg, OT_VCENTER);
        for (i = 0; i < 3; i++) {
            NSString *cap = opt_s(g_opt_chord[i]);
            CGFloat w = opt_text_size(cap, OF_SMALL, 10000.0, 0).width + OU(28);
            NSRect key;
            if (w < OU(54)) w = OU(54);
            key = NSMakeRect(x, top, ceil(w), h);
            opt_round(key, g_oc_raised, g_oc_edge, OU(5), 1.0);
            opt_draw_text(cap, key, OF_SMALL, g_oc_fg, OT_CENTER | OT_VCENTER);
            x = NSMaxX(key);
            if (i < 2) {
                opt_draw_text(@"+", NSMakeRect(x, top, OU(24), h), OF_BODY, g_oc_muted, OT_CENTER | OT_VCENTER);
                x += OU(24);
            }
        }
        opt_draw_text(opt_s(g_opt_chord_also), NSMakeRect(x + OU(16), top, b.size.width - x - OU(16), h), OF_SMALL,
                      g_oc_muted, OT_VCENTER);
        break;
    }
    default:
        break;
    }
}
- (BOOL)isAccessibilityElement
{
    return kind == OV_KEYS;
}
- (NSAccessibilityRole)accessibilityRole
{
    return kind == OV_KEYS ? NSAccessibilityStaticTextRole : [super accessibilityRole];
}
- (id)accessibilityValue
{
    if (kind != OV_KEYS) {
        return [super accessibilityValue];
    }
    return [NSString stringWithFormat:@"Switch styles during play: %s + %s + %s, %s", g_opt_chord[0], g_opt_chord[1],
                                      g_opt_chord[2], g_opt_chord_also];
}
@end

/* the mods' table: the page draws its frame, in the accent while the keyboard is on it */
@interface CivOptTable : NSTableView
@end
@implementation CivOptTable
- (BOOL)becomeFirstResponder
{
    BOOL ok = [super becomeFirstResponder];
    if (ok) {
        [self.enclosingScrollView scrollRectToVisible:NSInsetRect(self.enclosingScrollView.bounds, 0.0, -OU(8))];
        self.enclosingScrollView.superview.needsDisplay = YES;
    }
    return ok;
}
- (BOOL)resignFirstResponder
{
    BOOL ok = [super resignFirstResponder];
    self.enclosingScrollView.superview.needsDisplay = YES;
    return ok;
}
@end

/* CUSTOM-03: one row of the mods list (opt_mods_draw): the highlighted row raised, a rule below every row */
@interface CivOptRow : NSTableRowView
@end
@implementation CivOptRow
- (void)drawBackgroundInRect:(NSRect)dirty
{
    NSRect b = self.bounds;
    (void)dirty;
    opt_fill(b, self.selected ? g_oc_raised : g_oc_panel);
    opt_fill(NSMakeRect(b.origin.x, self.flipped ? NSMaxY(b) - 1.0 : b.origin.y, b.size.width, 1.0), g_oc_edge);
}
- (void)drawSelectionInRect:(NSRect)dirty
{
    [self drawBackgroundInRect:dirty];
}
- (NSBackgroundStyle)interiorBackgroundStyle
{
    return NSBackgroundStyleNormal;
}
- (BOOL)isEmphasized
{
    return NO;
}
@end

/* its content: the radio mark of the entry in use, its name, what it is and the Selected badge (texts are labels) */
@interface CivOptModCell : NSTableCellView {
  @public
    NSTextField *name, *what, *badge;
    BOOL used, live;
}
- (void)arrange;
@end
@implementation CivOptModCell
- (BOOL)isFlipped
{
    return YES;
}
- (void)place:(NSTextField *)t x:(CGFloat)x width:(CGFloat)w
{
    NSRect b = self.bounds;
    CGFloat h = ceil([t.cell cellSizeForBounds:NSMakeRect(0, 0, 10000.0, 10000.0)].height);
    t.frame = NSMakeRect(x - 2.0, floor((b.size.height - h) / 2.0), w > 4.0 ? w + 4.0 : 4.0, h);
}
- (void)arrange
{
    NSRect b = self.bounds;
    CGFloat right = NSMaxX(b), kx = right - OU(used ? 262 : 180), kw = OU(used ? 170 : 168);
    [self place:what x:kx width:kw];
    [self place:name x:OU(44) width:kx - OU(8) - OU(44)];
    [self place:badge x:right - OU(84) width:OU(74)];
    badge.hidden = !used;
}
- (void)setFrameSize:(NSSize)size
{
    [super setFrameSize:size];
    [self arrange];
}
- (void)drawRect:(NSRect)dirty
{
    NSRect b = self.bounds;
    (void)dirty;
    opt_indicator(OU(10), floor((b.size.height - OU(20)) / 2.0), used, NO, live);
    if (used) {
        NSRect r = NSMakeRect(NSMaxX(b) - OU(84), OU(6), OU(74), b.size.height - OU(12));
        opt_round(r, g_opt_contrast ? g_oc_selected : g_oc_edge, g_oc_edge, OU(5), 1.0);
    }
}
@end

/* Escape and Command+. close it, as Done */
@interface CivOptPanel : NSPanel
@end
@implementation CivOptPanel
- (void)cancelOperation:(id)sender
{
    (void)sender;
    [self performClose:nil];
}
@end

@interface CivOptions : NSObject <NSWindowDelegate, NSTableViewDataSource, NSTableViewDelegate>
- (void)act:(id)sender;
- (void)useMod:(id)sender;
- (void)displayOptionsChanged:(NSNotification *)n;
@end

/* ---- the controls (host_options.inc opt_create) ---- */
/* a text: its font (OF_*) and colour (OC_*); it wraps in the frame the layout gives it */
static NSTextField *opt_label(NSView *parent, const char *text, int font, int tint)
{
    NSTextField *t = [[NSTextField alloc] initWithFrame:NSZeroRect];
    t.stringValue = opt_s(text);
    t.editable = NO;
    t.selectable = NO;
    t.bezeled = NO;
    t.drawsBackground = NO;
    t.font = opt_font(font);
    t.textColor = opt_tint(tint);
    t.tag = tint;
    [g_opt_labels addObject:t];
    t.usesSingleLineMode = NO;
    t.lineBreakMode = NSLineBreakByWordWrapping;
    t.cell.wraps = YES;
    t.cell.scrollable = NO;
    t.cell.truncatesLastVisibleLine = YES;
    [parent addSubview:t];
    return t;
}

/* the palette anew (Increase Contrast switched while the window is open): the texts in their colours again; what
 * the state colours is the refresh's */
static void opt_recolor(void)
{
    opt_palette();
    for (NSTextField *t in g_opt_labels) {
        t.textColor = opt_tint((int)t.tag);
    }
    g_opt_table.backgroundColor = g_oc_panel;
    g_opt_panel.backgroundColor = g_oc_bg;
}

static CivOptView *opt_view(NSView *parent, int kind)
{
    CivOptView *v = [[CivOptView alloc] initWithFrame:NSZeroRect];
    v->kind = kind;
    [parent addSubview:v];
    return v;
}

static CivOptView *opt_symbol(NSView *parent, int symbol, int tint)
{
    CivOptView *v = opt_view(parent, OV_SYMBOL);
    v->symbol = symbol;
    v->tint = tint;
    return v;
}

/* a control: its face (OK_*) and group (OG_*); the Tab key reaches it after the one made before */
static CivOptButton *opt_button(NSView *parent, int id, const char *title, int kind, int group)
{
    CivOptButton *b = [[CivOptButton alloc] initWithFrame:NSZeroRect];
    b.cell = [[CivOptCell alloc] initTextCell:opt_s(title)];
    /* a radio is an on/off button here: AppKit would make one group of every NSButtonTypeRadio with one action in
     * one view (the play styles, the scalings and the scales share the page), and each state is the refresh's anyway;
     * the role told to accessibility is the radio button's (accessibilityRole) */
    [b setButtonType:kind == OK_CHECK ? NSButtonTypeSwitch
                     : kind == OK_BUTTON || kind == OK_DISCLOSE ? NSButtonTypeMomentaryChange
                                                                : NSButtonTypeOnOff];
    b.bordered = NO;
    b.title = opt_s(title);
    b.focusRingType = NSFocusRingTypeNone;     /* the face draws the keyboard's outline */
    b.target = g_opt_ctl;
    b.action = @selector(act:);
    b.tag = id;
    b->kind = kind;
    b->group = group;
    b->status = @"";
    g_opt_btn[id] = b;
    [parent addSubview:b];
    [g_opt_keyloop addObject:b];
    return b;
}

/* a page: a scroll view whose document is the page's view, as wide as the window */
static CivOptView *opt_page_make(int page)
{
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
    CivOptView *doc = [[CivOptView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
    doc->kind = OV_PAGE;
    sv.hasVerticalScroller = YES;
    sv.hasHorizontalScroller = NO;
    sv.autohidesScrollers = YES;
    sv.drawsBackground = NO;
    sv.borderType = NSNoBorder;
    sv.documentView = doc;
    sv.hidden = YES;
    [g_opt_content addSubview:sv];
    g_opt_sv[page] = sv;
    g_opt_doc[page] = doc;
    g_opt_title[page] = opt_label(doc, g_opt_headings[page], OF_SECTION, OC_TEXT);
    g_opt_desc[page] = opt_label(doc, g_opt_descriptions[page], OF_BODY, OC_MUTED);
    return doc;
}

static void opt_create_display(void)
{
    CivOptView *d = opt_page_make(OPT_PAGE_DISPLAY);
    NSPopUpButton *list;
    int i;
    g_opt_ptitle[0] = opt_label(d, "Play style", OF_HEADING, OC_TEXT);
    (void)opt_button(d, OPT_WINDOWED, "Windowed", OK_RADIO, OG_STYLE);
    (void)opt_button(d, OPT_SIMULATED, "Simulated Windows 3.1", OK_RADIO, OG_SUBTYPE);
    (void)opt_button(d, OPT_APPLE, "Simulated Apple System 7", OK_RADIO, OG_SUBTYPE);
    (void)opt_button(d, OPT_NATIVE, "OS native", OK_RADIO, OG_SUBTYPE);
    g_opt_native_status = opt_label(d, "Not available on macOS", OF_SMALL, OC_MUTED);
    g_opt_native_status.alignment = NSTextAlignmentRight;
    (void)opt_button(d, OPT_WINDOWLESS, "Windowless play", OK_RADIO, OG_STYLE);
    (void)opt_button(d, OPT_NATIVE_MENU, "OS native menu", OK_CHECK, OG_NONE);
    g_opt_ptitle[1] = opt_label(d, "Scaling", OF_HEADING, OC_TEXT);
    (void)opt_button(d, OPT_INTEGER, "Integer scaling", OK_RADIO, OG_SCALING);
    (void)opt_button(d, OPT_FIT, "Fit to window", OK_RADIO, OG_SCALING);
    (void)opt_button(d, OPT_ONE, "Original pixel density (1:1)", OK_RADIO, OG_SCALING);
    g_opt_popup_title = opt_label(d, "Draw popup content at:", OF_LABEL, OC_TEXT);
    for (i = 0; i < 3; i++) {
        char t[8];
        snprintf(t, sizeof t, "%dx", i + 1);
        (void)opt_button(d, OPT_POPUP + i, t, OK_RADIO, OG_POPUP);
    }
    g_opt_tool_title = opt_label(d, "Draw World Map and Status Windows at:", OF_LABEL, OC_TEXT);
    for (i = 0; i < 3; i++) {
        char t[8];
        snprintf(t, sizeof t, "%dx", i + 1);
        (void)opt_button(d, OPT_TOOL + i, t, OK_RADIO, OG_TOOL);
    }
    g_opt_scale_icon = opt_symbol(d, OPT_SYM_INFO_FILLED, OC_ACCENT);
    g_opt_scale_note = opt_label(d, "1:1 applies during gameplay. Intro and setup retain the last integer or fit setting.",
                                 OF_SMALL, OC_MUTED);
    g_opt_ptitle[2] = opt_label(d, "Filter", OF_HEADING, OC_TEXT);
    /* FILTER-65: one list (Sharp pixels, Smooth, Smooth with crisp edges, Scale2x / Scale3x); a row that cannot
     * change the picture shown now is grayed, "no effect now" (opt_refresh) */
    list = [[CivOptPopUp alloc] initWithFrame:NSMakeRect(0, 0, 260, 26) pullsDown:NO];
    list.bordered = NO;
    ((NSPopUpButtonCell *)list.cell).arrowPosition = NSPopUpNoArrow;
    list.autoenablesItems = NO;
    list.font = opt_font(OF_BODY);
    list.focusRingType = NSFocusRingTypeNone;
    for (i = 0; i < 4; i++) {
        [list addItemWithTitle:opt_s(g_filter_names[i])];
        list.lastItem.tag = i;
    }
    list.target = g_opt_ctl;
    list.action = @selector(act:);
    list.tag = OPT_FILTER;
    list.accessibilityLabel = @"Filter";
    list.cell.accessibilityLabel = @"Filter";  /* a control's element is its cell */
    g_opt_btn[OPT_FILTER] = list;
    [d addSubview:list];
    [g_opt_keyloop addObject:list];
    g_opt_filter_help = opt_label(d, "", OF_SMALL, OC_MUTED);
    (void)opt_button(d, OPT_CRT, "CRT Scanlines", OK_CHECK, OG_NONE);
    g_opt_ptitle[3] = opt_label(d, "Extras", OF_HEADING, OC_TEXT);
    (void)opt_button(d, OPT_INTRO, "4:3 aspect for 320x200 DOS intro screens", OK_CHECK, OG_NONE);
    (void)opt_button(d, OPT_GAME, "4:3 aspect for 320x200 DOS gameplay", OK_CHECK, OG_NONE);
    (void)opt_button(d, OPT_WHEEL, "Use mouse wheel to zoom in/out", OK_CHECK, OG_NONE);
}

static void opt_create_graphics(void)
{
    CivOptView *d = opt_page_make(OPT_PAGE_GRAPHICS);
    NSTableView *t;
    NSTableColumn *col;
    NSScrollView *tsv;
    int i;
    for (i = 0; i < OPT_CARDS; i++) {
        opt_button(d, OPT_CARD + i, g_opt_card_names[i], OK_CARD, OG_CARDS)->logo = g_opt_card_logos[i];
    }
    /* CUSTOM-03: the Custom card's list of graphics mods */
    g_opt_mods_title = opt_label(d, "Custom graphics mods", OF_HEADING, OC_TEXT);
    g_opt_mods_help_text = opt_label(d, g_opt_mods_help, OF_SMALL, OC_MUTED);
    t = [[CivOptTable alloc] initWithFrame:NSMakeRect(0, 0, 400, 100)];
    t.focusRingType = NSFocusRingTypeNone;     /* the page draws the keyboard's outline around the list */
    col = [[NSTableColumn alloc] initWithIdentifier:@"mod"];
    col.resizingMask = NSTableColumnAutoresizingMask;
    [t addTableColumn:col];
    t.headerView = nil;
    t.style = NSTableViewStylePlain;
    t.intercellSpacing = NSMakeSize(0.0, 0.0);
    t.backgroundColor = g_oc_panel;
    t.gridStyleMask = NSTableViewGridNone;
    t.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
    t.dataSource = g_opt_ctl;
    t.delegate = g_opt_ctl;
    t.target = g_opt_ctl;
    t.doubleAction = @selector(useMod:);
    t.allowsEmptySelection = YES;
    t.allowsMultipleSelection = NO;
    t.accessibilityLabel = @"Custom graphics mods";
    g_opt_table = t;
    tsv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 400, 100)];
    tsv.documentView = t;
    tsv.hasVerticalScroller = YES;
    tsv.autohidesScrollers = YES;
    tsv.drawsBackground = NO;
    tsv.borderType = NSNoBorder;
    [d addSubview:tsv];
    g_opt_table_sv = tsv;
    [g_opt_keyloop addObject:t];
    (void)opt_button(d, OPT_MODS_ADD, "Add mod\xE2\x80\xA6", OK_BUTTON, OG_NONE);
    (void)opt_button(d, OPT_MODS_REMOVE, "Remove", OK_BUTTON, OG_NONE);
    (void)opt_button(d, OPT_MODS_USE, "Use this mod", OK_BUTTON, OG_NONE);
    g_opt_mods_note = opt_label(d, "", OF_SMALL, OC_MUTED);
    (void)opt_button(d, OPT_MODS_KIT, "Create mod kit\xE2\x80\xA6", OK_BUTTON, OG_NONE);   /* MODERN-57 */
    /* the file locations' help (collapsible) and the restart note */
    (void)opt_button(d, OPT_FILES, "Graphics game files", OK_DISCLOSE, OG_NONE);
    g_opt_file_help_text = opt_label(d, g_opt_file_help, OF_SMALL, OC_MUTED);
    g_opt_restart_icon = opt_symbol(d, OPT_SYM_INFO, OC_ACCENT);
    g_opt_restart = opt_label(d, "New files take effect after restarting.", OF_SMALL, OC_MUTED);
    g_opt_keys = opt_view(d, OV_KEYS);
}

static void opt_create_audio(void)
{
    CivOptView *d = opt_page_make(OPT_PAGE_AUDIO);
    int i;
    for (i = 0; i < PAUDIO_SOURCES; i++) {
        opt_button(d, OPT_AUDIO + i, g_opt_audio_names[i], OK_AUDIO, OG_AUDIO)->logo = g_opt_audio_logos[i];
    }
    g_opt_custom_title = opt_label(d, "Custom audio files", OF_HEADING, OC_TEXT);
    g_opt_custom_help = opt_label(d,
                                  "Choose a WAV file from your sound folder or a ZIP audio pack. civ64 copies the sound "
                                  "files into the GameData folder as CustomMusicSfx.zip and uses them from there.",
                                  OF_SMALL, OC_MUTED);
    g_opt_path = opt_view(d, OV_PATH);
    g_opt_music_path = opt_label(g_opt_path, "No files selected", OF_BODY, OC_MUTED);
    g_opt_music_path.usesSingleLineMode = YES;
    g_opt_music_path.cell.wraps = NO;
    g_opt_music_path.lineBreakMode = NSLineBreakByTruncatingMiddle;
    (void)opt_button(d, OPT_MUSIC_BROWSE, "Choose file\xE2\x80\xA6", OK_BUTTON, OG_NONE);
    g_opt_fallback = opt_label(d, "Missing tracks use Windows audio.", OF_SMALL, OC_MUTED);
    g_opt_custom_restart = opt_label(d, "New files take effect after restarting.", OF_SMALL, OC_MUTED);
    (void)opt_button(d, OPT_SOUNDS, "The 24 sound files a pack can replace", OK_DISCLOSE, OG_NONE);
    g_opt_names = opt_label(d, "", OF_MONO, OC_TEXT);
}

/* the tabs above, the three pages, the footer's note with Retry save and Done below; then the Tab key's loop in the
 * order they were made (a hidden page's controls are passed over) */
static void opt_create(void)
{
    NSUInteger i, n;
    g_opt_keyloop = [NSMutableArray array];
    g_opt_labels = [NSMutableArray array];
    g_opt_tabbar = opt_view(g_opt_content, OV_TABS);
    for (i = 0; i < OPT_PAGES; i++) {
        (void)opt_button(g_opt_tabbar, OPT_TAB + (int)i, g_opt_page_names[i], OK_TAB, OG_TABS);
    }
    opt_create_display();
    opt_create_graphics();
    opt_create_audio();
    g_opt_footer_icon = opt_symbol(g_opt_content, OPT_SYM_CHECK_CIRCLE, OC_ACCENT);
    g_opt_footer = opt_label(g_opt_content, "", OF_BODY, OC_MUTED);
    (void)opt_button(g_opt_content, OPT_RETRY, "Retry save", OK_BUTTON, OG_NONE);
    (void)opt_button(g_opt_content, OPT_DONE, "Done", OK_BUTTON, OG_NONE);
    g_opt_btn[OPT_DONE].keyEquivalent = @"\r";
    g_opt_btn[OPT_RETRY].hidden = YES;
    n = g_opt_keyloop.count;
    for (i = 0; i < n; i++) {
        g_opt_keyloop[i].nextKeyView = g_opt_keyloop[(i + 1) % n];
    }
    g_opt_panel.initialFirstResponder = g_opt_btn[OPT_TAB + g_opt_page];
}

/* ---- the layout (host_options.inc opt_layout: its numbers, in units) ---- */
static void opt_put(NSView *v, CGFloat x, CGFloat y, CGFloat w, CGFloat h)
{
    v.frame = opt_r(x, y, w, h);
}

/* a label's height at the width w, units */
static CGFloat opt_text_units(NSTextField *t, CGFloat w)
{
    NSSize s = [t.cell cellSizeForBounds:NSMakeRect(0, 0, opt_u(w) + 4.0, 100000.0)];
    return ceil(s.height / OPT_U);
}

/* a label in the rectangle: at its top, or centred in it when its text is less high (vcenter).  A label's text
 * begins two points inside its frame: the frame is set that much wider */
static void opt_put_text(NSTextField *t, CGFloat x, CGFloat y, CGFloat w, CGFloat h, int vcenter)
{
    NSRect r = opt_r(x, y, w, h);
    if (vcenter) {
        CGFloat need = ceil([t.cell cellSizeForBounds:NSMakeRect(0, 0, r.size.width + 4.0, 100000.0)].height);
        if (need < r.size.height) {
            r.origin.y += floor((r.size.height - need) / 2.0 * g_opt_grid) / g_opt_grid;
            r.size.height = need;
        }
    }
    r.origin.x -= 2.0;
    r.size.width += 4.0;
    t.frame = r;
}

static void opt_page_head(int page, CGFloat margin, CGFloat inner)
{
    opt_put_text(g_opt_title[page], margin, 4, inner, 30, 0);
    opt_put_text(g_opt_desc[page], margin, 36, inner, 28, 0);
}

/* the Display page at cw units: the four panels two by two, or one below the other in a narrow window; its height */
static CGFloat opt_layout_display(CGFloat cw)
{
    CGFloat margin = 32, inner = cw - 2 * margin, gap = 16;
    int narrow = inner < 720, i;
    CGFloat pw = narrow ? inner : floor((inner - gap) / 2), x1 = margin, x2 = narrow ? margin : margin + pw + gap;
    /* MODERN-47: the scaling panel's popup row; MODERN-56: its tool windows' row */
    CGFloat playy = 76, scaley = narrow ? 508 : 76, filtery = narrow ? 944 : 512, extrasy = narrow ? 1204 : 512;
    CGFloat third = (pw - 60) / 3, step = third < 110 ? third : 110, sw = third < 106 ? third : 106;
    CGFloat nw = 180;                          /* "Not available on macOS" */
    CivOptView *d = g_opt_doc[OPT_PAGE_DISPLAY];
    BOOL noted = g_opt_native_status.stringValue.length > 0;
    opt_page_head(OPT_PAGE_DISPLAY, margin, inner);
    d->panel_count = 4;
    d->panels[0] = opt_r(x1, playy, pw, 420);
    d->panels[1] = opt_r(x2, scaley, pw, 420);
    d->panels[2] = opt_r(x1, filtery, pw, 244);
    d->panels[3] = opt_r(x2, extrasy, pw, 244);
    d->rule = NSMakeRect(opt_u(x1 + 20), opt_u(filtery + 182), opt_u(x1 + pw - 20) - opt_u(x1 + 20), 1.0);
    opt_put_text(g_opt_ptitle[0], x1 + 16, playy + 16, pw - 32, 28, 0);
    opt_put(g_opt_btn[OPT_WINDOWED], x1 + 12, playy + 52, pw - 24, 42);
    opt_put(g_opt_btn[OPT_SIMULATED], x1 + 48, playy + 96, pw - 60, 40);
    opt_put(g_opt_btn[OPT_APPLE], x1 + 48, playy + 136, pw - 60, 40);
    opt_put(g_opt_btn[OPT_NATIVE], x1 + 48, playy + 176, noted ? pw - 60 - nw - 8 : pw - 60, 40);
    opt_put_text(g_opt_native_status, x1 + pw - 20 - nw, playy + 176, nw, 40, 1);
    g_opt_native_status.hidden = !noted;
    opt_put(g_opt_btn[OPT_WINDOWLESS], x1 + 12, playy + 246, pw - 24, 42);
    opt_put(g_opt_btn[OPT_NATIVE_MENU], x1 + 48, playy + 290, pw - 60, 40);
    opt_put_text(g_opt_ptitle[1], x2 + 16, scaley + 16, pw - 32, 28, 0);
    opt_put(g_opt_btn[OPT_INTEGER], x2 + 12, scaley + 52, pw - 24, 44);
    opt_put(g_opt_btn[OPT_FIT], x2 + 12, scaley + 104, pw - 24, 44);
    opt_put(g_opt_btn[OPT_ONE], x2 + 12, scaley + 156, pw - 24, 44);
    opt_put_text(g_opt_popup_title, x2 + 60, scaley + 202, pw - 72, 26, 1);   /* indented under 1:1, as the subtypes */
    opt_put_text(g_opt_tool_title, x2 + 60, scaley + 278, pw - 72, 26, 1);
    for (i = 0; i < 3; i++) {
        opt_put(g_opt_btn[OPT_POPUP + i], x2 + 48 + i * step, scaley + 230, sw, 40);
        opt_put(g_opt_btn[OPT_TOOL + i], x2 + 48 + i * step, scaley + 306, sw, 40);
    }
    opt_put(g_opt_scale_icon, x2 + 20, scaley + 354, 24, 24);
    opt_put_text(g_opt_scale_note, x2 + 56, scaley + 354, pw - 76,
                 opt_text_units(g_opt_scale_note, pw - 76) <= 24 ? 24 : 60, 1);
    opt_put_text(g_opt_ptitle[2], x1 + 16, filtery + 16, pw - 32, 28, 0);
    opt_put(g_opt_btn[OPT_FILTER], x1 + 16, filtery + 54, pw - 32, 36);
    opt_put_text(g_opt_filter_help, x1 + 20, filtery + 100, pw - 40, 78, 0);
    opt_put(g_opt_btn[OPT_CRT], x1 + 12, filtery + 188, pw - 24, 42);
    opt_put_text(g_opt_ptitle[3], x2 + 16, extrasy + 16, pw - 32, 28, 0);
    opt_put(g_opt_btn[OPT_INTRO], x2 + 12, extrasy + 52, pw - 24, 56);
    opt_put(g_opt_btn[OPT_GAME], x2 + 12, extrasy + 112, pw - 24, 56);
    opt_put(g_opt_btn[OPT_WHEEL], x2 + 12, extrasy + 176, pw - 24, 56);
    return extrasy + 260;
}

/* the Graphics page: the cards four by two (two columns in a narrow window), the mods' panel (CUSTOM-03: its heading,
 * help, the list, Add / Remove / Use, the note and Create mod kit), the game files' panel (MODERN-52: the help and
 * the restart note, collapsible) and the switch chord */
static CGFloat opt_layout_graphics(CGFloat cw)
{
    CGFloat margin = 32, inner = cw - 2 * margin, gap = 16;
    int narrow = inner < 720, cols = inner < 840 ? 2 : 4, i;
    CGFloat cardw = floor((inner - (cols - 1) * gap) / cols), bw = narrow ? 136 : 168, rw = narrow ? 112 : 128;
    CGFloat helph = opt_text_units(g_opt_file_help_text, inner - 32) + 4;
    CGFloat modsh = opt_text_units(g_opt_mods_help_text, inner - 32) + 4;
    CGFloat listh = OPT_MODS_ROWS * OPT_MODS_ROW + 4, y, ly, by, ph, fy, row;
    CivOptView *d = g_opt_doc[OPT_PAGE_GRAPHICS];
    BOOL open = g_opt_expanded != 0;
    opt_page_head(OPT_PAGE_GRAPHICS, margin, inner);
    g_opt_card_cols = cols;
    for (i = 0; i < OPT_CARDS; i++) {
        opt_put(g_opt_btn[OPT_CARD + i], margin + (i % cols) * (cardw + gap), 76 + (i / cols) * 152, cardw, 136);
    }
    if (helph < 36) helph = 36;
    y = 76 + ((OPT_CARDS + cols - 1) / cols) * 152;
    ly = y + 48 + modsh;
    by = ly + listh + 12;
    ph = by + 44 + 8 + 44 + 8 - y;
    fy = y + ph + 16;
    d->panel_count = 2;
    d->panels[0] = opt_r(margin, fy, inner, open ? 88 + helph : 52);
    d->panels[1] = opt_r(margin, y, inner, ph);
    opt_put_text(g_opt_mods_title, margin + 16, y + 12, inner - 32, 28, 0);
    opt_put_text(g_opt_mods_help_text, margin + 16, y + 44, inner - 32, modsh, 0);
    /* the list: whole rows, in a frame two units around it */
    row = opt_u(OPT_MODS_ROW);
    g_opt_table_sv.frame = NSMakeRect(opt_u(margin + 18), opt_u(ly + 2),
                                      opt_u(margin + inner - 18) - opt_u(margin + 18), OPT_MODS_ROWS * row);
    d->list = NSInsetRect(g_opt_table_sv.frame, -OU(2), -OU(2));
    g_opt_table.rowHeight = row;
    g_opt_table.tableColumns.firstObject.width = g_opt_table_sv.contentSize.width;
    opt_put(g_opt_btn[OPT_MODS_ADD], margin + 16, by, bw, 44);
    opt_put(g_opt_btn[OPT_MODS_REMOVE], margin + 16 + bw + 8, by, rw, 44);
    opt_put(g_opt_btn[OPT_MODS_USE], margin + 16 + bw + 8 + rw + 8, by, bw, 44);
    opt_put_text(g_opt_mods_note, margin + 16, by + 52, inner - 32 - bw - 8, 44, 0);
    opt_put(g_opt_btn[OPT_MODS_KIT], margin + inner - 16 - bw, by + 52, bw, 44);
    y = fy;
    opt_put(g_opt_btn[OPT_FILES], margin + 8, y + 4, inner - 16, 44);
    opt_put_text(g_opt_file_help_text, margin + 16, y + 48, inner - 32, helph, 0);
    opt_put(g_opt_restart_icon, margin + 16, y + 52 + helph, 24, 24);
    opt_put_text(g_opt_restart, margin + 52, y + 52 + helph, inner - 68, 24, 1);
    g_opt_file_help_text.hidden = g_opt_restart_icon.hidden = g_opt_restart.hidden = !open;
    y += open ? 104 + helph : 68;
    opt_put(g_opt_keys, margin, y, inner, inner < 630 ? 74 : 40);
    return y + (inner < 630 ? 90 : 56);
}

/* the Audio page: the ten sources' rows (two lines high in a narrow window) and Custom's files */
static CGFloat opt_layout_audio(CGFloat cw)
{
    CGFloat margin = 32, inner = cw - 2 * margin, row = inner < 630 ? 76 : 48, y, helph, listh = 0, more;
    int columns = (int)((inner - 32) / OPT_SOUND_COLUMN), i;
    CivOptView *d = g_opt_doc[OPT_PAGE_AUDIO];
    NSRect field;
    opt_page_head(OPT_PAGE_AUDIO, margin, inner);
    for (i = 0; i < PAUDIO_SOURCES; i++) {
        opt_put(g_opt_btn[OPT_AUDIO + i], margin, 76 + i * row, inner, row);
    }
    if (columns < 1) columns = 1;
    if (columns > 4) columns = 4;
    if (columns != g_opt_sound_columns) {
        g_opt_sound_columns = columns;
        opt_sound_list();
    }
    if (g_opt_sounds_expanded) {
        listh = opt_text_units(g_opt_names, inner - 32) + 16;
    }
    helph = opt_text_units(g_opt_custom_help, inner - 32);
    if (helph < 36) helph = 36;
    more = helph - 36;                         /* the help's lines beyond two */
    y = 76 + PAUDIO_SOURCES * row + 16;
    d->panel_count = 1;
    d->panels[0] = opt_r(margin, y, inner, 236 + more + listh);
    opt_put_text(g_opt_custom_title, margin + 16, y + 12, inner - 32, 28, 0);
    opt_put_text(g_opt_custom_help, margin + 16, y + 44, inner - 32, helph, 0);
    y += more;
    opt_put(g_opt_path, margin + 16, y + 84, inner - 184, 44);
    field = g_opt_path.bounds;
    {
        CGFloat h = ceil([g_opt_music_path.cell cellSizeForBounds:NSMakeRect(0, 0, 10000.0, 10000.0)].height);
        g_opt_music_path.frame = NSMakeRect(OU(42) - 2.0, floor((field.size.height - h) / 2.0),
                                            field.size.width - OU(48) + 4.0, h);
    }
    opt_put(g_opt_btn[OPT_MUSIC_BROWSE], margin + inner - 152, y + 84, 136, 44);
    opt_put_text(g_opt_fallback, margin + 16, y + 136, inner - 32, 22, 0);
    opt_put_text(g_opt_custom_restart, margin + 16, y + 158, inner - 32, 24, 0);
    opt_put(g_opt_btn[OPT_SOUNDS], margin + 8, y + 186, inner - 16, 44);
    opt_put_text(g_opt_names, margin + 16, y + 232, inner - 32, listh > 0 ? listh - 12 : 0, 0);
    g_opt_names.hidden = !g_opt_sounds_expanded;
    return y + 252 + listh;
}

/* the whole window: the tabs (their bar inset three units), the page shown between them and the footer, the footer's
 * note beside Retry save (while a save failed) and Done.  A page higher than its view scrolls; with scroll bars that
 * take room (the system's "always"), the page is laid out again beside the bar */
static void opt_layout(void)
{
    NSSize cs;
    NSRect view;
    CGFloat W, H, cw, ch = 0, inset, tw;
    int i, pass, save, page = g_opt_page;
    if (g_opt_panel == nil || g_opt_laying || g_opt_footer == nil) {
        return;
    }
    g_opt_laying = 1;
    cs = g_opt_content.bounds.size;
    W = cs.width / OPT_U;
    H = cs.height / OPT_U;
    opt_put(g_opt_tabbar, 32, 24, W - 64, 44);
    inset = OU(3);
    tw = g_opt_tabbar.bounds.size.width - 2.0 * inset;
    for (i = 0; i < OPT_PAGES; i++) {
        CGFloat x0 = floor(inset + tw * i / 3.0), x1 = floor(inset + tw * (i + 1) / 3.0);
        g_opt_btn[OPT_TAB + i].frame = NSMakeRect(x0, inset, x1 - x0, g_opt_tabbar.bounds.size.height - 2.0 * inset);
    }
    save = !g_opt_btn[OPT_RETRY].hidden;
    opt_put(g_opt_footer_icon, 32, H - 72 + 18, 28, 28);
    opt_put_text(g_opt_footer, 74, H - 72, W - (save ? 424 : 252) - 42, 64, 1);
    opt_put(g_opt_btn[OPT_RETRY], W - 364, H - 62, 160, 44);
    opt_put(g_opt_btn[OPT_DONE], W - 192, H - 62, 160, 44);
    g_opt_content->rule = NSMakeRect(0.0, opt_u(H - 80), cs.width, 1.0);
    view = NSMakeRect(0.0, opt_u(90), cs.width, opt_u(H - 80) - opt_u(90));
    if (view.size.height < 0.0) view.size.height = 0.0;
    for (i = 0; i < OPT_PAGES; i++) {
        g_opt_sv[i].hidden = i != page;
    }
    g_opt_sv[page].frame = view;
    cw = cs.width / OPT_U;
    for (pass = 0; pass < 2; pass++) {
        ch = page == OPT_PAGE_DISPLAY    ? opt_layout_display(cw)
             : page == OPT_PAGE_GRAPHICS ? opt_layout_graphics(cw)
                                         : opt_layout_audio(cw);
        if (pass == 0 && opt_u(ch) > view.size.height && NSScroller.preferredScrollerStyle == NSScrollerStyleLegacy) {
            cw = (cs.width - [NSScroller scrollerWidthForControlSize:NSControlSizeRegular
                                                       scrollerStyle:NSScrollerStyleLegacy]) / OPT_U;
            continue;
        }
        break;
    }
    g_opt_doc[page].frame = NSMakeRect(0.0, 0.0, opt_u(cw),
                                       opt_u(ch) > view.size.height ? opt_u(ch) : view.size.height);
    g_opt_content.needsDisplay = YES;
    g_opt_tabbar.needsDisplay = YES;
    g_opt_doc[page].needsDisplay = YES;
    g_opt_laying = 0;
}

/* ---- the state (host_options.inc opt_refresh) ---- */
static void opt_set(int id, int on, int enabled)
{
    NSButton *b = g_opt_btn[id];
    if (b != nil) {
        b.state = on ? NSControlStateValueOn : NSControlStateValueOff;
        b.enabled = enabled ? YES : NO;
        b.needsDisplay = YES;
    }
}

static void opt_enable(int id, int enabled)
{
    if (g_opt_btn[id] != nil) {
        g_opt_btn[id].enabled = enabled ? YES : NO;
        g_opt_btn[id].needsDisplay = YES;
    }
}

static void opt_text(NSTextField *t, const char *s)
{
    NSString *v = opt_s(s);
    if (t != nil && ![t.stringValue isEqualToString:v]) {
        t.stringValue = v;
    }
}

/* a card's or an audio row's second text */
static void opt_status(int id, const char *s)
{
    CivOptButton *b = opt_btn(id);
    NSString *v = opt_s(s);
    if (b != nil && ![b->status isEqualToString:v]) {
        b->status = v;
        b.needsDisplay = YES;
    }
}

static int opt_custom_count(void)
{
    return g_custom.count != NULL ? g_custom.count() : 0;
}

static int opt_custom_selected(void)
{
    return g_custom.selected != NULL ? g_custom.selected() : -1;
}

static const char *opt_custom_name(int i)
{
    const char *n = g_custom.name != NULL ? g_custom.name(i) : NULL;
    return n != NULL ? n : "";
}

/* CUSTOM-03: what an entry is (its HM_MOD_* bits) */
static const char *opt_mod_kind(int kind)
{
    if (kind & HM_MOD_BUILTIN) return "Built-in Modern";
    if (kind & HM_MOD_MODERN) return "Modern pack";
    if ((kind & HM_MOD_CIVWIN) && (kind & HM_MOD_CIVDOS)) return "CivWin and CivDOS mod";
    if (kind & HM_MOD_CIVWIN) return "CivWin mod";
    if (kind & HM_MOD_CIVDOS) return "CivDOS mod";
    return "Not checked yet";
}

/* the Custom card's status, *ready (it can be chosen) and *chosen (marked) (opt_custom_card, no built-in entry) */
static const char *opt_custom_card(int *ready, int *chosen)
{
    static char name[512];
    int count = opt_custom_count(), sel = opt_custom_selected();
    int st = g_custom.state != NULL ? g_custom.state() : 0, pending = present_profile_pending();
    int visible = present_profile_visible();
    *ready = 0;
    *chosen = (st & HM_CUSTOM_CHOSEN) != 0;
    if (count <= 0) {
        *chosen = 0;
        return "No mods added";
    }
    if (sel < 0 || sel >= count) {
        *chosen = 0;
        return "No mod chosen";
    }
    if (st & HM_CUSTOM_REFUSED) return "Mod cannot be used";
    *ready = 1;
    if (st & HM_CUSTOM_RESTART) return *chosen ? "After a restart" : "Restart to use";
    if (*chosen && pending >= 0 && pending != visible) return "After Settings";
    snprintf(name, sizeof name, "%s", opt_custom_name(sel)[0] ? opt_custom_name(sel) : "Available");
    return name;
}

/* a style card whose files are missing: it picks them (the DOS VGA / EGA cards share the DOS files; PC-98's own) */
static int opt_card_needs_files(int s)
{
    int d = g_gfx_driver[s];
    if (present_profile(g_gfx_profile[s]) == NULL) return 1;
    return s == HM_GFX_PC98 && d >= 0 && !present_dos_driver_ready(d);
}

/* the mods list's note about the highlighted entry */
static void opt_mods_note(int cs)
{
    char note[1200];
    int count = opt_custom_count(), sel = opt_custom_selected(), i = g_opt_cursor;
    if (count <= 0) {
        snprintf(note, sizeof note, "No mods added. Add one to choose it for the Custom card.");
    } else if (i < 0) {
        note[0] = '\0';
    } else {
        int kind = g_custom.kind != NULL ? g_custom.kind(i) : 0, used = i == sel;
        const char *what = used && (cs & HM_CUSTOM_LIVE)      ? "the Custom card shows it in this run"
                           : used && (cs & HM_CUSTOM_RESTART) ? "the Custom card shows it after a restart"
                           : kind & HM_MOD_NOW                ? "once used, the Custom card shows it at once"
                           : kind & (HM_MOD_MODERN | HM_MOD_CIVWIN | HM_MOD_CIVDOS)
                               ? "the Custom card shows it after a restart"
                               : "it is checked when the Custom card first uses it";
        if (used && (cs & HM_CUSTOM_REFUSED)) {
            const char *why = g_custom.reason != NULL ? g_custom.reason() : NULL;
            snprintf(note, sizeof note, "%s cannot be used: %s", opt_custom_name(i)[0] ? opt_custom_name(i) : "The mod",
                     why != NULL && why[0] ? why : "it could not be opened.");
        } else {
            snprintf(note, sizeof note, "%s%s: %s%s%s.", opt_custom_name(i), used ? " (Selected)" : "",
                     kind ? opt_mod_kind(kind) : "", kind ? "; " : "", what);
        }
    }
    opt_text(g_opt_mods_note, note);
}

static void opt_mods(int cs)
{
    int count = opt_custom_count(), sel = opt_custom_selected(), act = g_custom.action != NULL;
    if (g_opt_cursor >= count) g_opt_cursor = count - 1;
    if (g_opt_cursor < 0 && count > 0) g_opt_cursor = sel >= 0 && sel < count ? sel : 0;
    g_opt_table.enabled = count > 0 ? YES : NO;
    [g_opt_table reloadData];
    if (g_opt_cursor >= 0) {
        [g_opt_table selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)g_opt_cursor] byExtendingSelection:NO];
    } else {
        [g_opt_table deselectAll:nil];
    }
    opt_enable(OPT_MODS_ADD, act);
    opt_enable(OPT_MODS_KIT, act);
    opt_enable(OPT_MODS_REMOVE, act && g_opt_cursor >= 0);
    opt_enable(OPT_MODS_USE, act && g_opt_cursor >= 0 && g_opt_cursor != sel);
    opt_mods_note(cs);
}

/* OPT-STATE-005: what the shown frame uses now beside the kept choice */
static void opt_scale_note(char *s, size_t n, int policy)
{
    const PresentLayout *L = present_view_layout();
    int one = present_one_to_one(), active = present_one_to_one_active(), used;
    if (L == NULL) {
        snprintf(s, n, "1:1 applies during gameplay. Intro and setup retain the last integer or fit setting.");
        return;
    }
    if (active) used = snprintf(s, n, "Shown now at 1:1, one screen pixel for each game pixel.");
    else if (L->policy == PRESENT_INTEGER && L->kx == L->ky)
        used = snprintf(s, n, "Shown now in whole steps of %d.", (int)L->kx);
    else if (L->policy == PRESENT_INTEGER)
        used = snprintf(s, n, "Shown now in whole steps, %d across and %d down (4:3).", (int)L->kx, (int)L->ky);
    else if (policy == PRESENT_FIT) used = snprintf(s, n, "Shown now fitted to the window.");
    else if (L->an != L->ad && L->cw >= L->w && L->ch >= L->h)
        used = snprintf(s, n, "Shown now fitted: no whole step keeps the 4:3 shape here.");
    else used = snprintf(s, n, "Shown now fitted: no whole step fits this window.");
    if (used < 0 || (size_t)used >= n) used = 0;
    if (one && !active) {
        snprintf(s + used, n - (size_t)used, " 1:1 begins in gameplay; until then %s applies.",
                 policy == PRESENT_FIT ? "Fit to window" : "Integer scaling");
    }
}

/* OPT-AUDIO-CUSTOM-02/03: the 24 names in the columns the page has room for (opt_layout_audio), each with what became
 * of it in the pack in use */
static void opt_sound_list(void)
{
    static const char *const reasons[] = {"not in pack", "replaced", "not a WAV", "too large", "unreadable",
                                          "twice in ZIP"};
    char text[2048];
    size_t used = 0;
    int i, loaded = hm_alt_sounds_available();
    text[0] = '\0';
    for (i = 0; i < HM_ALT_N && used < sizeof text; i++) {
        int r = hm_alt_sound_reason(i), k;
        const char *name = hm_alt_sound_name(i);
        k = loaded ? snprintf(text + used, sizeof text - used, "%-13s%-13s", name != NULL ? name : "",
                              reasons[r >= 0 && r < 6 ? r : 0])
                   : snprintf(text + used, sizeof text - used, "%-13s", name != NULL ? name : "");
        if (k < 0 || (size_t)k >= sizeof text - used) break;
        used += (size_t)k;
        if (i < HM_ALT_N - 1 && used + 3 < sizeof text) {
            if (i % g_opt_sound_columns == g_opt_sound_columns - 1) {
                text[used++] = '\n';
            } else {
                text[used++] = ' ';
                text[used++] = ' ';
            }
            text[used] = '\0';
        }
    }
    opt_text(g_opt_names, text);
}

static void opt_refresh(void)
{
    PDisplayAxes di, de;
    int i, policy, filter, aspect, waits, style, cs, profile, visible, pending, page = g_opt_page;
    int custom_ready, custom_chosen;
    const PresentLayout *L;
    char note[400], footer[400], waiting[160];
    if (g_opt_panel == nil) {
        return;
    }
    g_opt_busy++;
    profile = present_profile_to_come();
    visible = present_profile_visible();
    if (visible == PRESENT_PROFILE_WINDOWS && present_modern_active()) visible = PRESENT_PROFILE_MODERN;
    pending = profile != visible ? profile : -1;
    present_get_options(&policy, &filter, &aspect);
    waits = hm_display(&di, &de);
    style = waits ? di.style : de.style;
    cs = g_custom.state != NULL ? g_custom.state() : 0;

    /* Graphics: the cards */
    {
        const char *st = opt_custom_card(&custom_ready, &custom_chosen);
        opt_set(OPT_CARD_CUSTOM, custom_chosen, custom_ready && g_custom.action != NULL);
        opt_status(OPT_CARD_CUSTOM, st);
        if (!custom_chosen) cs &= ~HM_CUSTOM_CHOSEN;
    }
    for (i = 0; i < HM_GFX_STYLES; i++) {
        int gs = hm_graphics_state(i), d = g_gfx_driver[i], ed = g_opt_card_edition[i];
        int ready = (gs & HM_GFX_READY) != 0, selected = (gs & HM_GFX_CHOSEN) != 0, shown = (gs & HM_GFX_SHOWN) != 0;
        int pick = 0, modcard;
        const char *status;
        if (opt_card_needs_files(i)) {
            ready = 0;
            selected = 0;
            pick = !g_opt_restart_ed[ed] && g_edition_hook != NULL;
            status = g_opt_restart_ed[ed] ? "Restart to load files" : "Choose files\xE2\x80\xA6";
        } else if (!ready) {
            status = "Files not usable";       /* refused at the start */
        } else if (selected && !shown) {
            status = "After Settings";
        } else if (shown && !selected) {
            status = "Shown now";
        } else {
            status = g_opt_restart_ed[ed] ? "Restart for new files" : "Available";
        }
        /* CUSTOM-03: Custom chosen: the card of the style shown with it is not marked */
        modcard = (i == HM_GFX_WINDOWS && (cs & HM_CUSTOM_MOD_WIN)) ||
                  (d >= 0 && d == present_dos_driver_shown() && (cs & HM_CUSTOM_MOD_DOS));
        if ((cs & HM_CUSTOM_CHOSEN) && selected) {
            selected = 0;
            if (ready) status = (cs & HM_CUSTOM_RESTART) ? "Shown now" : modcard ? "Restart to use" : "Available";
        } else if (modcard && ready && selected && !(cs & HM_CUSTOM_CHOSEN)) {
            status = "After a restart";
        }
        opt_set(OPT_CARD + i, selected, ready || pick);
        opt_status(OPT_CARD + i, status);
    }
    waiting[0] = '\0';
    for (i = 0; i < HM_EDITIONS - 1; i++) {
        if (g_opt_restart_ed[i]) {
            size_t n = strlen(waiting);
            snprintf(waiting + n, sizeof waiting - n, "%s%s", n ? ", " : "", g_opt_edition_names[i]);
        }
    }
    if (waiting[0]) {
        snprintf(note, sizeof note, "Restart civ64 to use the new files for: %s.", waiting);
        opt_text(g_opt_restart, note);
    } else {
        opt_text(g_opt_restart, "New files take effect after restarting.");
    }
    opt_mods(cs);

    /* Display: the play style as chosen while it waits for the mouse; OS native windows not built on macOS */
    opt_set(OPT_WINDOWED, style == PDISPLAY_WINDOWED, 1);
    opt_set(OPT_WINDOWLESS, style == PDISPLAY_WINDOWLESS, (g_display.caps & PDISPLAY_CAN_WINDOWLESS) != 0);
    opt_set(OPT_SIMULATED, style == PDISPLAY_WINDOWED && de.subtype == PDISPLAY_WIN31, style == PDISPLAY_WINDOWED);
    opt_set(OPT_APPLE, style == PDISPLAY_WINDOWED && de.subtype == PDISPLAY_SYSTEM75,
            style == PDISPLAY_WINDOWED && (g_display.caps & PDISPLAY_CAN_SYSTEM75) != 0);
    {
        int row = hm_native_windows_row();
        opt_set(OPT_NATIVE, style == PDISPLAY_WINDOWED && de.subtype == PDISPLAY_NATIVE,
                style == PDISPLAY_WINDOWED && row != HM_GW_ROW_NOT_BUILT);
        opt_text(g_opt_native_status, row == HM_GW_ROW_NOT_BUILT ? "Not available on macOS" : "");
    }
    opt_set(OPT_NATIVE_MENU, waits ? di.menu : de.menu, (g_display.caps & PDISPLAY_CAN_MENU) != 0);
    opt_set(OPT_INTEGER, !present_one_to_one() && policy != PRESENT_FIT, 1);
    opt_set(OPT_FIT, !present_one_to_one() && policy == PRESENT_FIT, 1);
    opt_set(OPT_ONE, present_one_to_one(), 1);
    for (i = 0; i < 3; i++) {
        opt_set(OPT_POPUP + i, present_popup_scale() == i + 1, present_one_to_one());
        opt_set(OPT_TOOL + i, present_tool_scale() == i + 1, present_one_to_one());
    }
    g_opt_popup_title.textColor = present_one_to_one() ? g_oc_fg : g_oc_muted;
    g_opt_tool_title.textColor = g_opt_popup_title.textColor;
    L = present_view_layout();
    {
        int fitted = policy == PRESENT_FIT || (L != NULL && L->policy == PRESENT_FIT && !present_one_to_one_active());
        /* FILTER-65: the list and the choice's note (host_options.inc opt_refresh) */
        NSPopUpButton *list = (NSPopUpButton *)g_opt_btn[OPT_FILTER];
        int row = filter_row(filter), r;
        for (r = 0; r < 4 && list != nil; r++) {
            NSMenuItem *it = [list itemAtIndex:r];
            int ok = filter_ok(r);
            it.enabled = ok || r == row ? YES : NO;
            it.title = ok || r == row ? opt_s(g_filter_names[r])
                                      : [NSString stringWithFormat:@"%@ \u2014 no effect now", opt_s(g_filter_names[r])];
        }
        if (list != nil && list.indexOfSelectedItem != row) [list selectItemAtIndex:row];
        opt_text(g_opt_filter_help,
                 row != 0 && !filter_ok(row)
                     ? (row == 2 ? "No effect with the current scaling: every pixel step is whole, so it looks like "
                                   "Sharp pixels."
                                 : "No effect with the current scaling: one pixel of the art is one pixel of the screen.")
                 : row == 1 ? "Neighbouring pixels are blended (bilinear), like the smooth output of DOSBox."
                 : row == 2 ? (fitted ? "Only the uneven pixel steps of a picture fitted to the window are blended."
                                      : "Only the uneven pixel steps of a fitted picture are blended. With the current "
                                        "scaling it looks like Sharp pixels.")
                 : row == 3 ? "Stair-steps are rounded without adding colours (Scale2x, Scale3x and their repeats)."
                            : "Every pixel is a clean block, as the original looked.");
    }
    opt_scale_note(note, sizeof note, policy);
    opt_text(g_opt_scale_note, note);
    opt_set(OPT_CRT, present_crt(), 1);
    opt_set(OPT_INTRO, (aspect & PRESENT_ASPECT_4_3) != 0, 1);
    opt_set(OPT_GAME, (aspect & PRESENT_ASPECT_PLAY) != 0, 1);
    opt_set(OPT_WHEEL, g_wheel_zoom, 1);
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
    opt_enable(OPT_GAME, 0);
    opt_enable(OPT_WHEEL, 0);
#endif

    /* Audio: the ten sources; Custom's files */
    for (i = 0; i < PAUDIO_SOURCES; i++) {
        int state = hm_audio_ready(i), ready = (state & PAUDIO_READY) == PAUDIO_READY;
        int restart = g_opt_restart_ed[OPT_ED_MUSIC];
        const char *s = i == PAUDIO_WINDOWS ? ""
                        : i == PAUDIO_CUSTOM
                            ? (ready ? (restart ? "Restart for new files" : "")
                                     : restart ? "Restart to load files" : "No files selected")
                        : ready                      ? ""
                        : (state & PAUDIO_BUILT)     ? "Files not loaded"
                                                     : "Not available yet";
        opt_set(OPT_AUDIO + i, hm_audio_source() == i, ready);
        opt_status(OPT_AUDIO + i, s);          /* the row in use shows the Selected badge in its place */
    }
    opt_enable(OPT_MUSIC_BROWSE, g_edition_hook != NULL);
    {
        int loaded = 0, refused = 0, media = (hm_audio_ready(PAUDIO_CUSTOM) & PAUDIO_MEDIA) != 0;
        int restart = g_opt_restart_ed[OPT_ED_MUSIC];
        opt_text(g_opt_music_path, restart ? "GameData/CustomMusicSfx.zip (after a restart)"
                                   : media ? "GameData/CustomMusicSfx.zip"
                                           : "No files selected");
        g_opt_music_path.font = opt_font(restart || media ? OF_MONO : OF_BODY);   /* a path in the fixed pitch */
        for (i = 0; i < HM_ALT_N; i++) {
            int r = hm_alt_sound_reason(i);
            loaded += r == HM_ALT_LOADED;
            refused += r != HM_ALT_LOADED && r != HM_ALT_MISSING;
        }
        if (loaded > 0 && refused > 0) {
            snprintf(note, sizeof note,
                     "%d of 24 sounds replaced, %d files not usable; the others use Windows audio.", loaded, refused);
        } else if (loaded > 0) {
            snprintf(note, sizeof note, "%d of 24 sounds replaced; the others use Windows audio.", loaded);
        } else {
            snprintf(note, sizeof note, "Missing sounds use Windows audio.");
        }
        opt_text(g_opt_fallback, note);
        opt_text(g_opt_custom_restart, restart ? "Restart civ64 to use the newly chosen sound files."
                                               : "New files take effect after restarting.");
    }
    opt_sound_list();

    /* OPT-STATE-006: when each page's changes show */
    if (page == OPT_PAGE_GRAPHICS && pending >= 0 && pending != visible) {
        static const int names[] = {0, 1, 3, 4, 6, HM_GFX_STYLES};   /* a profile's card (Modern: Custom's) */
        int card = pending == PRESENT_PROFILE_DOS
                       ? (present_dos_driver_to_come() == 2 ? 5 : present_dos_driver_to_come() == 1 ? 2 : 1)
                       : names[pending < 6 ? pending : 0];
        snprintf(footer, sizeof footer, "%s graphics show when you close Settings. New files apply after a restart.",
                 g_opt_card_names[card]);
    } else if (page == OPT_PAGE_GRAPHICS && (cs & HM_CUSTOM_CHOSEN) && (cs & HM_CUSTOM_RESTART)) {
        snprintf(footer, sizeof footer,
                 "Custom graphics show after you restart civ64. New files apply after a restart.");
    } else if (page == OPT_PAGE_GRAPHICS && !(cs & HM_CUSTOM_CHOSEN) &&
               (((cs & HM_CUSTOM_MOD_WIN) && profile == PRESENT_PROFILE_WINDOWS) ||
                ((cs & HM_CUSTOM_MOD_DOS) && profile == PRESENT_PROFILE_DOS))) {
        snprintf(footer, sizeof footer,
                 "The mod stays in the %s graphics until you restart civ64. New files apply after a restart.",
                 profile == PRESENT_PROFILE_DOS ? "DOS" : "Windows");
    } else if (page == OPT_PAGE_GRAPHICS && visible == PRESENT_PROFILE_DOS &&
               present_dos_driver_to_come() != present_dos_driver_shown()) {
        int d = present_dos_driver_to_come();
        snprintf(footer, sizeof footer, "%s graphics show when you close Settings. New files apply after a restart.",
                 g_opt_card_names[d == 2 ? 5 : d == 1 ? 2 : 1]);
    } else if (page == OPT_PAGE_GRAPHICS) {
        snprintf(footer, sizeof footer,
                 "A style you choose shows when you close Settings. New files apply after a restart.");
    } else if (page == OPT_PAGE_DISPLAY && waits) {
        snprintf(footer, sizeof footer, "%s",
                 di.style == PDISPLAY_WINDOWLESS
                     ? "Windowless play starts when the game lets go of the mouse (a menu, a drag or a wait for a key)."
                     : "Windowed play returns when the game lets go of the mouse (a menu, a drag or a wait for a "
                       "key).");
    } else if (page == OPT_PAGE_DISPLAY && di.style != de.style) {
        snprintf(footer, sizeof footer, "Windowless play is not in this build, so play is windowed.");
    } else if (page == OPT_PAGE_DISPLAY && di.subtype != de.subtype) {
        snprintf(footer, sizeof footer, "%s",
                 di.subtype == PDISPLAY_SYSTEM75
                     ? "Simulated Apple System 7 is not available yet, so Simulated Windows 3.1 is used."
                     : "OS native windows are not available on macOS, so Simulated Windows 3.1 is used.");
    } else if (page == OPT_PAGE_DISPLAY && de.menu && present_profile_visible() != PRESENT_PROFILE_WINDOWS) {
        snprintf(footer, sizeof footer,
                 "The OS native menu shows with the Windows graphics. The other styles show their own menus.");
    } else if (page == OPT_PAGE_DISPLAY && hm_display_unknown()) {
        snprintf(footer, sizeof footer,
                 "A display setting in civ64.cfg is not understood. It is kept, and the choices shown are used.");
    } else if (page == OPT_PAGE_DISPLAY) {
        snprintf(footer, sizeof footer,
                 "Display changes apply at once. Windowless play and 1:1 finish switching when you close Settings.");
    } else {
        snprintf(footer, sizeof footer,
                 "Audio changes apply from the next sound. New sound files apply after a restart.");
    }
    /* OPT-STATE-003: a failed save outranks the page's note, with Retry save beside Done until a save succeeds */
    {
        int saved = hm_settings_saved();
        if (saved == HM_SETTINGS_UNSAVED) {
            snprintf(footer, sizeof footer, "Used this session; could not save your settings.");
        } else if (saved == HM_SETTINGS_NO_FILE) {
            snprintf(footer, sizeof footer, "Used this session only: there is no settings folder for your account.");
        }
        g_opt_btn[OPT_RETRY].hidden = saved == HM_SETTINGS_UNSAVED ? NO : YES;
    }
    opt_text(g_opt_footer, footer);
    /* the tabs, and everything in its place again: a text's lines, a disclosure, Retry save */
    for (i = 0; i < OPT_PAGES; i++) {
        opt_set(OPT_TAB + i, i == page, 1);
    }
    for (i = 1; i < OPT_IDS; i++) {
        g_opt_btn[i].needsDisplay = YES;
    }
    g_opt_busy--;
    opt_layout();
}

/* ---- the actions (host_options.inc opt_command) ---- */
/* an edition's files (hm_edition_choose refuses while a host box is open: this window is the one open now) */
static void opt_edition(int ed)
{
    int r;
    if (ed < 0 || ed >= HM_EDITIONS || g_opt_picking) {
        return;
    }
    g_opt_picking = 1;
    g_host_box--;
    r = hm_edition_choose(ed);
    g_host_box++;
    g_opt_picking = 0;
    if (r) {
        g_opt_restart_ed[ed] = 1;
    }
}

static void opt_command(int id)
{
    if (g_opt_picking || g_opt_busy) {
        return;
    }
    if (id >= OPT_TAB && id < OPT_TAB + OPT_PAGES) {
        /* a tab: its page from the top (the tab's own state is the refresh's) */
        if (g_opt_page != id - OPT_TAB) {
            g_opt_page = id - OPT_TAB;
            [g_opt_sv[g_opt_page].contentView scrollToPoint:NSZeroPoint];
            [g_opt_sv[g_opt_page] reflectScrolledClipView:g_opt_sv[g_opt_page].contentView];
        }
    } else if (id == OPT_FILES) {
        g_opt_expanded = !g_opt_expanded;
    } else if (id == OPT_SOUNDS) {
        g_opt_sounds_expanded = !g_opt_sounds_expanded;
    } else if (id == OPT_DONE) {
        [g_opt_panel performClose:nil];
        return;
    } else if (id == OPT_RETRY) {
        settings_changed();                    /* OPT-STATE-003: the run's values again */
    } else if (id == OPT_CARD_CUSTOM) {
        if (g_custom.action != NULL) {
            g_opt_picking = 1;
            (void)g_custom.action(HM_CUSTOM_CHOOSE, -1, (__bridge void *)g_opt_panel);
            g_opt_picking = 0;
        }
    } else if (id == OPT_MODS_KIT) {
        if (g_custom.action != NULL) {
            g_opt_picking = 1;
            (void)g_custom.action(HM_CUSTOM_KIT, -1, (__bridge void *)g_opt_panel);
            g_opt_picking = 0;
        }
    } else if (id == OPT_MODS_ADD || id == OPT_MODS_REMOVE || id == OPT_MODS_USE) {
        if (g_custom.action != NULL) {
            g_opt_picking = 1;
            if (id == OPT_MODS_ADD) {
                int at = g_custom.action(HM_CUSTOM_ADD, -1, (__bridge void *)g_opt_panel);
                if (at >= 0) g_opt_cursor = at;
            } else if (g_opt_cursor >= 0) {
                (void)g_custom.action(id == OPT_MODS_USE ? HM_CUSTOM_USE : HM_CUSTOM_REMOVE, g_opt_cursor,
                                      (__bridge void *)g_opt_panel);
            }
            g_opt_picking = 0;
        }
    } else if (id >= OPT_CARD && id < OPT_CARD + HM_GFX_STYLES) {
        int s = id - OPT_CARD;
        if (opt_card_needs_files(s)) {
            /* MODERN-52: a card without its files picks them (GAMEDATA-61: copied into GameData) */
            if (!g_opt_restart_ed[g_opt_card_edition[s]]) opt_edition(g_opt_card_edition[s]);
        } else {
            if (g_custom.action != NULL) (void)g_custom.action(HM_CUSTOM_LEAVE, s, (__bridge void *)g_opt_panel);
            (void)hm_graphics_choose(s);
        }
    } else if (id == OPT_MUSIC_BROWSE) {
        opt_edition(OPT_ED_MUSIC);
    } else if (id == OPT_WINDOWED || id == OPT_WINDOWLESS) {
        PDisplayAxes di, de;
        int shown = hm_display(&di, &de) ? di.style : de.style;
        if (shown != (id == OPT_WINDOWLESS ? PDISPLAY_WINDOWLESS : PDISPLAY_WINDOWED)) {
            (void)hm_display_choose_style(id == OPT_WINDOWLESS);
        }
    } else if (id == OPT_SIMULATED) {
        (void)hm_display_choose_subtype(PDISPLAY_WIN31);
    } else if (id == OPT_APPLE) {
        (void)hm_display_choose_subtype(PDISPLAY_SYSTEM75);
    } else if (id == OPT_NATIVE) {
        /* not built on macOS: the row stays disabled */
    } else if (id == OPT_NATIVE_MENU) {
        command(CMD_NATIVE_MENU);
    } else if (id == OPT_INTEGER || id == OPT_FIT) {
        if (present_one_to_one()) command(CMD_ONE);
        command(id == OPT_INTEGER ? CMD_INTEGER : CMD_FIT);
    } else if (id == OPT_ONE) {
        if (!present_one_to_one()) command(CMD_ONE);
    } else if (id >= OPT_POPUP && id < OPT_POPUP + 3) {
        hm_choose_popup_scale(id - OPT_POPUP + 1);
    } else if (id >= OPT_TOOL && id < OPT_TOOL + 3) {
        hm_choose_tool_scale(id - OPT_TOOL + 1);
    } else if (id == OPT_FILTER) {
        /* FILTER-65: the row chosen, when it can change the picture (else the list shows the filter in effect) */
        static const int cmds[4] = {CMD_NEAREST, CMD_SMOOTH, CMD_SHARP, CMD_SCALENX};
        NSPopUpButton *list = (NSPopUpButton *)g_opt_btn[OPT_FILTER];
        int row = list != nil ? (int)list.indexOfSelectedItem : -1;
        if (row >= 0 && row < 4 && filter_ok(row)) command(cmds[row]);
    } else if (id == OPT_CRT) {
        command(CMD_CRT);
    } else if (id == OPT_INTRO) {
        command(CMD_ASPECT);
    } else if (id == OPT_GAME) {
        command(CMD_ASPECT_PLAY);
    } else if (id == OPT_WHEEL) {
        command(CMD_WHEEL);
    } else if (id >= OPT_AUDIO && id < OPT_AUDIO + PAUDIO_SOURCES) {
        if (hm_audio_source() != id - OPT_AUDIO) (void)hm_audio_choose(id - OPT_AUDIO);   /* OPT-AUDIO-CORE-02 */
    }
    hm_update_menu();
    opt_refresh();
}

@implementation CivOptions
- (void)act:(id)sender
{
    opt_command((int)[(NSControl *)sender tag]);
}
- (void)useMod:(id)sender
{
    (void)sender;
    if (g_opt_table.clickedRow >= 0) {
        g_opt_cursor = (int)g_opt_table.clickedRow;
        opt_command(OPT_MODS_USE);
    }
}
- (void)windowWillClose:(NSNotification *)n
{
    (void)n;
    [NSApp stopModal];
}
- (void)windowDidChangeBackingProperties:(NSNotification *)n
{
    (void)n;
    g_opt_grid = g_opt_panel.backingScaleFactor >= 2.0 ? 2.0 : 1.0;
    opt_layout();
}
/* Increase Contrast switched while the window is open */
- (void)displayOptionsChanged:(NSNotification *)n
{
    (void)n;
    opt_recolor();
    opt_refresh();
}
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView
{
    (void)tableView;
    return opt_custom_count();
}
- (NSTableRowView *)tableView:(NSTableView *)tableView rowViewForRow:(NSInteger)row
{
    CivOptRow *v = [tableView makeViewWithIdentifier:@"civoptrow" owner:self];
    (void)row;
    if (v == nil) {
        v = [[CivOptRow alloc] initWithFrame:NSZeroRect];
        v.identifier = @"civoptrow";
    }
    return v;
}
- (NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(NSTableColumn *)column row:(NSInteger)row
{
    CivOptModCell *v = [tableView makeViewWithIdentifier:@"civopt" owner:self];
    int i = (int)row, sel = opt_custom_selected();
    (void)column;
    if (v == nil) {
        v = [[CivOptModCell alloc] initWithFrame:NSMakeRect(0, 0, 400, opt_u(OPT_MODS_ROW))];
        v.identifier = @"civopt";
        v->name = opt_label(v, "", OF_BODY, OC_TEXT);
        v->what = opt_label(v, "", OF_SMALL, OC_MUTED);
        v->badge = opt_label(v, "Selected", OF_SMALL, OC_TEXT);
        v->what.alignment = NSTextAlignmentRight;
        v->badge.alignment = NSTextAlignmentCenter;
        for (NSTextField *t in @[v->name, v->what, v->badge]) {
            t.usesSingleLineMode = YES;
            t.cell.wraps = NO;
            t.lineBreakMode = NSLineBreakByTruncatingTail;
        }
        v.textField = v->name;
    }
    v->used = i == sel;
    v->live = tableView.enabled;
    v->name.stringValue = opt_s(opt_custom_name(i));
    v->name.font = opt_font(v->used ? OF_LABEL : OF_BODY);
    v->name.textColor = v->live ? g_oc_fg : g_oc_muted;
    v->what.stringValue = opt_s(opt_mod_kind(g_custom.kind != NULL ? g_custom.kind(i) : 0));
    v->what.textColor = g_oc_muted;
    v->badge.textColor = g_oc_fg;
    [v arrange];
    v.needsDisplay = YES;
    return v;
}
- (void)tableViewSelectionDidChange:(NSNotification *)n
{
    (void)n;
    if (g_opt_busy) {
        return;                                /* the refresh's own selection */
    }
    g_opt_cursor = (int)g_opt_table.selectedRow;
    opt_refresh();
}
@end

/* the window's content at first: the Windows dialog's client, in units, no larger than the screen's free part (the
 * Display page then fits without scrolling on a 13-inch screen: 942 units, 766 points) */
static NSRect opt_first_content(NSScreen *screen)
{
    NSUInteger mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable;
    NSRect c = NSMakeRect(0, 0, ceil(OU(OPT_W)), ceil(OU(OPT_H)));
    if (screen != nil) {
        NSRect free = screen.visibleFrame, f = [NSWindow frameRectForContentRect:c styleMask:mask];
        CGFloat dw = f.size.width - free.size.width, dh = f.size.height - free.size.height;
        if (dw > 0.0) c.size.width -= dw;
        if (dh > 0.0) c.size.height -= dh;
        if (c.size.width < ceil(OU(OPT_MIN_W))) c.size.width = ceil(OU(OPT_MIN_W));
        if (c.size.height < ceil(OU(OPT_MIN_H))) c.size.height = ceil(OU(OPT_MIN_H));
    }
    return c;
}

/* the window: a standard title bar in the dark appearance over the palette's background, the drawn content below */
static void options_build(void)
{
    NSScreen *screen = g_win != nil && g_win.screen != nil ? g_win.screen : NSScreen.mainScreen;
    NSRect content = opt_first_content(screen);
    opt_palette();
    g_opt_grid = screen != nil && screen.backingScaleFactor < 2.0 ? 1.0 : 2.0;
    g_opt_page = OPT_PAGE_DISPLAY;             /* MODERN-60: it opens on Display */
    g_opt_ctl = [[CivOptions alloc] init];
    g_opt_panel = [[CivOptPanel alloc] initWithContentRect:content
                                                 styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                           NSWindowStyleMaskResizable
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    g_opt_panel.title = @"Options";
    g_opt_panel.releasedWhenClosed = NO;
    g_opt_panel.hidesOnDeactivate = NO;
    g_opt_panel.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    g_opt_panel.titlebarAppearsTransparent = YES;
    g_opt_panel.backgroundColor = g_oc_bg;
    g_opt_panel.contentMinSize = NSMakeSize(ceil(OU(OPT_MIN_W)), ceil(OU(OPT_MIN_H)));
    g_opt_content = [[CivOptView alloc] initWithFrame:content];
    g_opt_content->kind = OV_CONTENT;
    g_opt_content.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    g_opt_panel.contentView = g_opt_content;
    opt_create();
    g_opt_panel.delegate = g_opt_ctl;
    [NSWorkspace.sharedWorkspace.notificationCenter addObserver:g_opt_ctl
                                                       selector:@selector(displayOptionsChanged:)
                                                           name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                                                         object:nil];
}

static void options_release(void)
{
    int i;
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:g_opt_ctl];
    g_opt_table.dataSource = nil;
    g_opt_table.delegate = nil;
    g_opt_panel.delegate = nil;
    for (i = 0; i < OPT_IDS; i++) g_opt_btn[i] = nil;
    for (i = 0; i < OPT_PAGES; i++) {
        g_opt_title[i] = g_opt_desc[i] = nil;
        g_opt_sv[i] = nil;
        g_opt_doc[i] = nil;
    }
    for (i = 0; i < 4; i++) g_opt_ptitle[i] = nil;
    g_opt_native_status = g_opt_popup_title = g_opt_tool_title = g_opt_scale_note = g_opt_filter_help = nil;
    g_opt_mods_title = g_opt_mods_help_text = g_opt_mods_note = g_opt_file_help_text = g_opt_restart = nil;
    g_opt_custom_title = g_opt_custom_help = g_opt_music_path = g_opt_fallback = g_opt_custom_restart = nil;
    g_opt_names = g_opt_footer = nil;
    g_opt_scale_icon = g_opt_restart_icon = g_opt_footer_icon = g_opt_path = g_opt_keys = nil;
    g_opt_table = nil;
    g_opt_table_sv = nil;
    g_opt_keyloop = nil;
    g_opt_labels = nil;
    g_opt_tabbar = g_opt_content = nil;
    g_opt_panel = nil;
    g_opt_ctl = nil;
}

/* "Options…" (Command+,): application modal; the game paused meanwhile (PAU1) and a close request ignored (UX1) */
static void options_show(void)
{
    if (g_quiet || g_opt_panel != nil || g_host_box > 0) {
        return;
    }
    view_current();
    @autoreleasepool {
        options_build();
        opt_refresh();
        g_host_box++;
        hm_pause_begin();
        [NSApp activateIgnoringOtherApps:YES];
        [g_opt_panel center];
        [NSApp runModalForWindow:g_opt_panel];
        [g_opt_panel orderOut:nil];
        hm_pause_end();
        g_host_box--;
        options_release();
    }
    hm_update_menu();
}

/* ---- tests: the window's pages as PNG files --------------------------------------------------------------------
 * With the environment variable CIV64_OPTIONS_SHOTS=<folder> (an absolute path) the Options window is built once the
 * game runs, never shown, drawn into bitmaps at two pixels a point and written as <folder>/<name>.png; then the
 * process ends (exit code 0).  For that run the application takes no part in the screen: it cannot be activated
 * (NSApplicationActivationPolicyProhibited, hm_init_app), its game window is made hidden (hm_create_window_ex) and
 * never enters full screen, and it plays no sound (the restore's quiet mode).  Nothing in a normal run reads it.
 *
 * CIV64_OPTIONS_STATE lists the pictures, separated by ';', each "<name>[:<key>=<value>[,<key>=<value>...]]" (default
 * "display:page=display;graphics:page=graphics;audio:page=audio"); the keys apply in their order and a setting chosen
 * stays for the pictures after it:
 *   page=display|graphics|audio   the page shown
 *   size=<W>x<H>                  the window's content in points (default: as it opens)
 *   scroll=<N>                    the page scrolled N points down
 *   files=0|1, sounds=0|1         the two disclosures
 *   do=<control>                  a control chosen as with the Space key, for those that only keep a choice or show
 *                                 something in the window: integer, fit, crt, intro, game, wheel, filter0..3,
 *                                 card0..6 (a card with its files), audio0..9, tab0..2, files, sounds; a choice is
 *                                 saved, so do= is done only with CIV64_SETTINGS_DIR set (a scratch settings folder)
 *   focus=<control>               the keyboard on a control (the names above and tab0..2, windowed, windowless,
 *                                 simulated, apple, one, popup1..3, tool1..3, filter, list, add, remove, use, kit,
 *                                 files, browse, sounds, custom, done)
 *   hot=<control>                 the mouse over a control
 *   press=<control>               the mouse button held down on a control
 *   contrast=0|1                  the Increase Contrast palette
 *   mods=demo|real                demo: five invented entries in the mods list (its rows' look; no file is read)
 *   row=<N>                       the mods list's highlighted row
 *   frame=0|1                     1: the window's frame (the title bar) too, where AppKit draws it off screen
 *   walk=<N>                      N presses of the Tab key from the page's tab, as with the system's keyboard
 *                                 navigation on; the controls reached are written to <folder>/<name>.txt */
static const char *const g_opt_demo_names[5] = {"Mod-civdata4.zip", "Civ-Modern.zip", "Mod-CivWinCountersV3.zip",
                                                "Mod-CivWinSNES_WIP3A.zip", "Mod-DOSTileSetCivColours_v5.zip"};
static int opt_demo_count(void)
{
    return 5;
}
static const char *opt_demo_name(int i)
{
    return i >= 0 && i < 5 ? g_opt_demo_names[i] : "";
}
static int opt_demo_kind(int i)
{
    return i == 1 ? (HM_MOD_MODERN | HM_MOD_NOW) : i == 4 ? HM_MOD_CIVDOS : HM_MOD_CIVWIN;
}
static int opt_demo_selected(void)
{
    return 1;
}
static int opt_demo_state(void)
{
    return HM_CUSTOM_LIVE;
}

static int opt_shot_id(const char *name, int *safe)
{
    static const struct {
        const char *name;
        int id, safe;
    } ids[] = {{"integer", OPT_INTEGER, 1},      {"fit", OPT_FIT, 1},           {"crt", OPT_CRT, 1},
               {"intro", OPT_INTRO, 1},          {"game", OPT_GAME, 1},         {"wheel", OPT_WHEEL, 1},
               {"windowed", OPT_WINDOWED, 0},    {"windowless", OPT_WINDOWLESS, 0}, {"simulated", OPT_SIMULATED, 0},
               {"apple", OPT_APPLE, 0},          {"native_menu", OPT_NATIVE_MENU, 0}, {"one", OPT_ONE, 0},
               {"filter", OPT_FILTER, 0},        {"add", OPT_MODS_ADD, 0},      {"remove", OPT_MODS_REMOVE, 0},
               {"use", OPT_MODS_USE, 0},         {"kit", OPT_MODS_KIT, 0},      {"files", OPT_FILES, 1},
               {"browse", OPT_MUSIC_BROWSE, 0},  {"sounds", OPT_SOUNDS, 1},     {"custom", OPT_CARD_CUSTOM, 0},
               {"done", OPT_DONE, 0},            {"retry", OPT_RETRY, 0}};
    static const struct {
        const char *prefix;
        int id, from, n, safe;
    } runs[] = {{"card", OPT_CARD, 0, HM_GFX_STYLES, 1}, {"audio", OPT_AUDIO, 0, PAUDIO_SOURCES, 1},
                {"popup", OPT_POPUP, 1, 3, 0},           {"tool", OPT_TOOL, 1, 3, 0},
                {"tab", OPT_TAB, 0, OPT_PAGES, 1}};
    size_t i;
    *safe = 0;
    for (i = 0; i < sizeof ids / sizeof ids[0]; i++) {
        if (strcmp(name, ids[i].name) == 0) {
            *safe = ids[i].safe;
            return ids[i].id;
        }
    }
    for (i = 0; i < sizeof runs / sizeof runs[0]; i++) {
        size_t len = strlen(runs[i].prefix);
        if (strncmp(name, runs[i].prefix, len) == 0 && name[len] >= '0' && name[len] <= '9' && name[len + 1] == '\0') {
            int k = name[len] - '0' - runs[i].from;
            if (k >= 0 && k < runs[i].n) {
                *safe = runs[i].safe;
                return runs[i].id + k;
            }
        }
    }
    return 0;
}

static void opt_shot_write(const char *dir, const char *name, int frame)
{
    NSView *v = frame && g_opt_content.superview != nil ? g_opt_content.superview : g_opt_content;
    NSRect b = v.bounds;
    NSBitmapImageRep *rep;
    NSString *path = [NSString stringWithFormat:@"%@/%@.png", opt_s(dir), opt_s(name)];
    [g_opt_content layoutSubtreeIfNeeded];
    {
        /* a table makes its rows' views when its window is on the screen: here it never is */
        NSRange rows = [g_opt_table rowsInRect:g_opt_table.visibleRect];
        NSUInteger i;
        for (i = rows.location; i < NSMaxRange(rows); i++) {
            (void)[g_opt_table rowViewAtRow:(NSInteger)i makeIfNecessary:YES];
            (void)[g_opt_table viewAtColumn:0 row:(NSInteger)i makeIfNecessary:YES];
        }
    }
    rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                  pixelsWide:(NSInteger)ceil(b.size.width * 2.0)
                                                  pixelsHigh:(NSInteger)ceil(b.size.height * 2.0)
                                               bitsPerSample:8
                                             samplesPerPixel:4
                                                    hasAlpha:YES
                                                    isPlanar:NO
                                              colorSpaceName:NSDeviceRGBColorSpace
                                                 bytesPerRow:0
                                                bitsPerPixel:0];
    rep = [rep bitmapImageRepByRetaggingWithColorSpace:NSColorSpace.sRGBColorSpace];
    rep.size = b.size;
    [v cacheDisplayInRect:b toBitmapImageRep:rep];
    if (![[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path atomically:YES]) {
        fprintf(stderr, "[options shots] %s: not written\n", path.fileSystemRepresentation);
    } else {
        fprintf(stderr, "[options shots] %s %dx%d points\n", path.fileSystemRepresentation, (int)b.size.width,
                (int)b.size.height);
    }
}

/* every control of the page shown that can be used must be what the window finds under its own middle (no text or
 * view lies over it): the mouse's way to it, which a window that is not on the screen cannot be sent */
static void opt_shot_hits(const char *name)
{
    NSView *top = g_opt_content.superview != nil ? g_opt_content.superview : g_opt_content;
    int id, n = 0, bad = 0;
    for (id = 1; id < OPT_IDS; id++) {
        NSButton *v = g_opt_btn[id];
        NSRect seen;
        NSPoint p;
        NSView *hit;
        if (v == nil || !v.enabled || v.hiddenOrHasHiddenAncestor) {
            continue;
        }
        seen = v.bounds;                       /* scrolled out of sight: not asked */
        if (v.enclosingScrollView != nil) {
            NSClipView *clip = v.enclosingScrollView.contentView;
            seen = NSIntersectionRect(seen, [v convertRect:clip.bounds fromView:clip]);
        }
        if (seen.size.width < 2.0 || seen.size.height < 2.0) {
            continue;
        }
        p = [v convertPoint:NSMakePoint(NSMidX(seen), NSMidY(seen)) toView:top];   /* the top view has no superview */
        hit = [top hitTest:p];
        n++;
        if (hit != v) {
            bad++;
            fprintf(stderr, "[options shots] %s: \"%s\" is under a %s\n", name, v.title.UTF8String,
                    NSStringFromClass([hit class]).UTF8String);
        }
    }
    fprintf(stderr, "[options shots] %s: %d controls under the mouse's point, %d covered\n", name, n, bad);
}

/* walk=<N>: the Tab key's stops from the page's tab */
static void opt_shot_walk(const char *dir, const char *name, int n)
{
    NSString *path = [NSString stringWithFormat:@"%@/%@.txt", opt_s(dir), opt_s(name)];
    NSMutableString *out = [NSMutableString string];
    int i;
    g_opt_shot_keys = 1;
    [g_opt_panel makeFirstResponder:g_opt_btn[OPT_TAB + g_opt_page]];
    for (i = 0; i <= n; i++) {
        id r = g_opt_panel.firstResponder;
        NSCell *c = [r isKindOfClass:[NSButton class]] ? [(NSButton *)r cell] : nil;   /* what accessibility is told */
        NSString *what = c != nil ? [NSString stringWithFormat:@"%@ %@ \"%@\" %@", c.accessibilityRole,
                                                               c.accessibilitySubrole ?: @"-",
                                                               c.accessibilityTitle ?: c.accessibilityLabel,
                                                               c.accessibilityValue ?: @""]
                                  : NSStringFromClass([r class]);
        [out appendFormat:@"%d %@\n", i, what];
        [g_opt_panel selectNextKeyView:nil];
    }
    g_opt_shot_keys = 0;
    (void)[out writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:NULL];
}

static void opt_shots_run(void)
{
    const char *dir = getenv("CIV64_OPTIONS_SHOTS"), *spec = getenv("CIV64_OPTIONS_STATE");
    const char *settings = getenv("CIV64_SETTINGS_DIR");
    int scratch = settings != NULL && settings[0] == '/';   /* do= saves settings: only into a scratch folder (as
                                                             * mac_user_root, an absolute path) */
    HmCustomHooks real = g_custom;
    char *copy, *shot, *next;
    if (spec == NULL || spec[0] == '\0') {
        spec = "display:page=display;graphics:page=graphics;audio:page=audio";
    }
    copy = strdup(spec);
    if (dir == NULL || copy == NULL) {
        free(copy);
        return;
    }
    if (!scratch) {
        fprintf(stderr, "[options shots] CIV64_SETTINGS_DIR is not set: do= is not done (no real settings changed)\n");
    }
    view_current();
    @autoreleasepool {
        options_build();
        g_opt_grid = 2.0;
        opt_refresh();
        for (shot = copy; shot != NULL && *shot != '\0'; shot = next) {
            char *keys, *key, *more;
            int frame = 0, walk = 0, scroll = 0;
            CivOptButton *hot = nil, *held = nil;
            next = strchr(shot, ';');
            if (next != NULL) *next++ = '\0';
            keys = strchr(shot, ':');
            if (keys != NULL) *keys++ = '\0';
            for (key = keys; key != NULL && *key != '\0'; key = more) {
                char *value;
                int safe = 0, id;
                more = strchr(key, ',');
                if (more != NULL) *more++ = '\0';
                value = strchr(key, '=');
                if (value == NULL) continue;
                *value++ = '\0';
                id = opt_shot_id(value, &safe);
                if (strcmp(key, "page") == 0) {
                    g_opt_page = strcmp(value, "graphics") == 0 ? OPT_PAGE_GRAPHICS
                                 : strcmp(value, "audio") == 0  ? OPT_PAGE_AUDIO
                                                                : OPT_PAGE_DISPLAY;
                } else if (strcmp(key, "size") == 0) {
                    int w = 0, h = 0;
                    if (sscanf(value, "%dx%d", &w, &h) == 2 && w >= 200 && h >= 200 && w <= 4000 && h <= 6000) {
                        [g_opt_panel setContentSize:NSMakeSize(w, h)];
                    }
                } else if (strcmp(key, "files") == 0) {
                    g_opt_expanded = atoi(value) != 0;
                } else if (strcmp(key, "sounds") == 0) {
                    g_opt_sounds_expanded = atoi(value) != 0;
                } else if (strcmp(key, "contrast") == 0) {
                    g_opt_shot_contrast = atoi(value) != 0;
                    opt_recolor();
                } else if (strcmp(key, "mods") == 0) {
                    g_custom = real;
                    if (strcmp(value, "demo") == 0) {
                        g_custom.count = opt_demo_count;
                        g_custom.name = opt_demo_name;
                        g_custom.kind = opt_demo_kind;
                        g_custom.selected = opt_demo_selected;
                        g_custom.state = opt_demo_state;
                    }
                } else if (strcmp(key, "row") == 0) {
                    g_opt_cursor = atoi(value);
                } else if (strcmp(key, "frame") == 0) {
                    frame = atoi(value) != 0;
                } else if (strcmp(key, "walk") == 0) {
                    walk = atoi(value);
                } else if (strcmp(key, "scroll") == 0) {
                    scroll = atoi(value);
                } else if (strcmp(key, "do") == 0 && !scratch) {
                    fprintf(stderr, "[options shots] %s: do=%s not done\n", shot, value);
                } else if (strcmp(key, "do") == 0 && strncmp(value, "filter", 6) == 0 && value[6] >= '0' &&
                           value[6] <= '3' && value[7] == '\0') {
                    [(NSPopUpButton *)g_opt_btn[OPT_FILTER] selectItemAtIndex:value[6] - '0'];
                    opt_command(OPT_FILTER);
                } else if (strcmp(key, "do") == 0) {
                    /* only what keeps a choice: nothing that opens a panel or changes the game's window */
                    if (safe && g_opt_btn[id].enabled && !g_opt_btn[id].hiddenOrHasHiddenAncestor &&
                        !(id >= OPT_CARD && id < OPT_CARD_CUSTOM && opt_card_needs_files(id - OPT_CARD))) {
                        [g_opt_btn[id] performClick:nil];
                    } else {
                        fprintf(stderr, "[options shots] %s: do=%s not done\n", shot, value);
                    }
                } else if (strcmp(key, "focus") == 0) {
                    opt_refresh();
                    (void)[g_opt_panel makeFirstResponder:strcmp(value, "list") == 0 ? (NSView *)g_opt_table
                                                          : id > 0                    ? (NSView *)g_opt_btn[id]
                                                                                      : nil];
                } else if (strcmp(key, "hot") == 0) {
                    hot = opt_btn(id);
                } else if (strcmp(key, "press") == 0) {
                    held = opt_btn(id);
                }
            }
            opt_refresh();
            {
                /* no further than the page's end, as the scroll wheel */
                NSClipView *clip = g_opt_sv[g_opt_page].contentView;
                NSRect want = clip.bounds;
                want.origin = NSMakePoint(0.0, scroll);
                [clip scrollToPoint:[clip constrainBoundsRect:want].origin];
                [g_opt_sv[g_opt_page] reflectScrolledClipView:clip];
            }
            if (hot != nil) hot->hot = YES;
            if (held != nil) [held highlight:YES];
            if (walk > 0) opt_shot_walk(dir, shot, walk);
            opt_shot_hits(shot);
            opt_shot_write(dir, shot, frame);
            if (hot != nil) hot->hot = NO;
            if (held != nil) [held highlight:NO];
        }
        g_custom = real;
        fprintf(stderr, "[options shots] application active: %d; in front: %s\n", (int)NSApp.active,
                NSWorkspace.sharedWorkspace.frontmostApplication.localizedName.UTF8String);
        options_release();
    }
    free(copy);
}

/* every 50 ms from the application's run loop: once the start has finished (the settings' and Custom's hooks set, a
 * frame laid out) and four more ticks have passed, or after 20 seconds as things are */
static void opt_shots_tick(void)
{
    static int ticks, ready, done;
    if (done) {
        return;
    }
    ticks++;
    if (g_settings_hook != NULL && g_custom.state != NULL && present_view_layout() != NULL) {
        ready++;
    }
    if (ready >= 4 || ticks >= 400) {
        done = 1;
        if (ready < 4) {
            fprintf(stderr, "[options shots] the start did not finish; drawn as things are\n");
        }
        opt_shots_run();
        fflush(stderr);
        exit(0);
    }
}

/* 1 in a run that only renders the Options window (CIV64_OPTIONS_SHOTS); the first call arms it */
static int options_shots_wanted(void)
{
    static int wanted = -1;
    if (wanted < 0) {
        const char *p = getenv("CIV64_OPTIONS_SHOTS");
        wanted = p != NULL && p[0] == '/';
        if (wanted) {
            NSTimer *t = [NSTimer timerWithTimeInterval:0.05
                                                repeats:YES
                                                  block:^(NSTimer *timer) {
                                                      (void)timer;
                                                      opt_shots_tick();
                                                  }];
            g_state_quiet = 1;                 /* no sound; the game's waits not sat out */
            [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
        }
    }
    return wanted;
}
