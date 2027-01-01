/*
 * pmst_int.h - the Modern startup screens' modules among themselves (MODERN-16; pmst.h).
 *
 * The layout, colours, clocks and screens are ported from the accepted Civ1RE Modern implementation (the abandoned
 * Civ1RE project's reconstructed/native-c/Civilization: include/civ_modern_layout.h, civ_startup_animation.h,
 * src/civ_modern_presentation.c, civ_modern_motion.c, civ_creation_story.c, civ_new_game.c and civ_startup_menu.c;
 * its GFX-031/034/039/040/042/043 owner, visually accepted by the user as EV-196).  Every number below is that
 * implementation's; docs/modern-civ1re-conformance.md maps each to its source.  Portable C.
 */
#ifndef CIV_PRESENT_MODERN_PMST_INT_H
#define CIV_PRESENT_MODERN_PMST_INT_H

#include <stddef.h>
#include <stdint.h>

/* ---- the logical canvas (civ_modern_layout.h) ------------------------------------------------------------------- */
#define PMST_W 1280
#define PMST_H 800
#define PMST_PIXELS ((size_t)PMST_W * PMST_H)

typedef struct PmstRect {
    int32_t l, t, r, b;                 /* half open, canvas pixels */
} PmstRect;

/* the title menu: centre 640, 360 wide; rows of 34 from 501, the OK face right aligned in the panel */
#define PMST_MENU_PANEL_L 460
#define PMST_MENU_PANEL_T 490
#define PMST_MENU_PANEL_R 820
#define PMST_MENU_PANEL_B 758
#define PMST_MENU_ITEM_L 468
#define PMST_MENU_ITEM_R 812
#define PMST_MENU_ITEM_TOP 501
#define PMST_MENU_ITEM_H 34
#define PMST_MENU_ITEMS 6
#define PMST_MENU_TEXT_W 320            /* the row (344) less its text insets (24): CIV_MODERN_LAYOUT_MENU_TEXT_WIDTH */
#define PMST_MENU_OK_L 642
#define PMST_MENU_OK_T 713
#define PMST_MENU_OK_R 802
#define PMST_MENU_OK_B 749
#define PMST_ROW_TEXT_L 14              /* a row's text insets */
#define PMST_ROW_TEXT_R 10
/* the five setup and name pages: the panel centred at 904, 420 wide; content inset 20; Go Back above OK at the right */
#define PMST_SETUP_PANEL_L 694
#define PMST_SETUP_PANEL_T 102
#define PMST_SETUP_PANEL_R 1114
#define PMST_SETUP_PANEL_B 715
#define PMST_SETUP_CONTENT_L 714
#define PMST_SETUP_CONTENT_R 1094
#define PMST_SETUP_CONTENT_W 380
#define PMST_SETUP_HEADING_T 120
#define PMST_SETUP_HEADING_B 170
#define PMST_OPTION_TOP 179
#define PMST_OPTION_H 40
#define PMST_TRIBE_OPTION_H 28
#define PMST_OPTION_TEXT_W 356          /* the content (380) less the row's text insets (24) */
#define PMST_BUTTON_L 934
#define PMST_BUTTON_R 1094
#define PMST_BACK_T 607
#define PMST_BACK_B 649
#define PMST_OK_T 661
#define PMST_OK_B 703
#define PMST_NAME_L 714
#define PMST_NAME_T 325
#define PMST_NAME_R 1094
#define PMST_NAME_B 387
#define PMST_NAME_TEXT_X 12
#define PMST_NAME_TEXT_Y 10
#define PMST_NAME_MAX 31                /* CIV_NEW_GAME_NAME_CAPACITY 32 less the terminator */

PmstRect pmst_menu_item_rect(int i);
PmstRect pmst_option_rect(int i, int tribe_page);
int pmst_contains(PmstRect r, int32_t x, int32_t y);

/* ---- the colours (civ_modern_presentation.c), 0x00RRGGBB ------------------------------------------------------ */
#define PMST_INK 0x131517u
#define PMST_STONE 0x212528u
#define PMST_HOVER 0x2d3738u
#define PMST_TURQUOISE 0x7fcec2u
#define PMST_SELECTED 0x2d7775u
#define PMST_GOLD 0xa78d58u
#define PMST_IVORY 0xeee8d5u
#define PMST_DISABLED 0x686c68u

/* ---- the Intro's timeline (civ_startup_animation.h, the Modern timeline), 60 Hz ticks ------------------------ */
#define PMST_CREDIT_COUNT 20
#define PMST_CREDIT_START 60u
#define PMST_CREDIT_SLOT 180u
#define PMST_CREDIT_VISIBLE 165u
#define PMST_PAN_END (PMST_CREDIT_START + PMST_CREDIT_COUNT * PMST_CREDIT_SLOT)     /* 3660: 61 s */
#define PMST_TRANSITION (PMST_PAN_END + 3463u - 3356u)  /* 3767: DOS transition less DOS skip landing */
#define PMST_TITLE (PMST_TRANSITION + 69u)              /* 3836 */
#define PMST_CLEAR (PMST_TITLE + 428u)                  /* 4264 */
#define PMST_MENU (PMST_CLEAR + 125u)                   /* 4389: 73.15 s */
enum { PMST_PHASE_PANORAMA = 0, PMST_PHASE_TITLE, PMST_PHASE_MENU };
typedef struct PmstIntro {
    uint32_t tick;                      /* the timeline's tick, at most PMST_MENU */
    int phase;
    int32_t background_x;               /* the pan, 0..640 */
} PmstIntro;
/* the Intro at ms since it began (skipped: at the menu, civ_startup_animation_finish) */
void pmst_intro_at(uint64_t ms, int skipped, PmstIntro *out);
/* the credit shown at the tick, PMST_CREDIT_COUNT for none */
int pmst_intro_credit(const PmstIntro *a);

/* ---- the Birth's story clock (civ_creation_story.c) ------------------------------------------------------------ */
#define PMST_STORY_INITIAL 1000u
#define PMST_STORY_DURATION_MS 175017u
typedef struct PmstStory {
    uint32_t tick;
    int complete;
    int picture;                        /* 0..7: birth-01..08 */
    int line;                           /* 0..43: STR# 139 index line + 1 */
    int text_visible;
    unsigned brightness;                /* 0..40 */
} PmstStory;
void pmst_story_at(uint64_t elapsed_ms, PmstStory *s);
/* the picture's motion window in us since the story began (civ_creation_story_cycle_window) */
int pmst_story_cycle_window(int picture, uint64_t *first_us, uint64_t *last_us);

/* ---- the motion (civ_modern_motion.c) -------------------------------------------------------------------------- */
typedef struct PmstMotionPixel {
    uint32_t offset, base;
    uint8_t band, group, strength, reserved;
} PmstMotionPixel;
typedef struct PmstMotion {
    PmstMotionPixel *px;
    size_t count;
    unsigned scene, bands;
    int prepared;
} PmstMotion;
/* scene 0..7 is birth-01..08 over the fitted 1280 x 800 art; intro: scene 0's first band over the arrived panorama */
int pmst_motion_prepare(const uint32_t *pixels, unsigned scene, int intro, PmstMotion *out);
void pmst_motion_free(PmstMotion *m);
int pmst_motion_apply(const PmstMotion *m, uint64_t time_ms, unsigned brightness, uint32_t *pixels);

/* ---- the type (pmst_text.c): the pack's Georgia atlases --------------------------------------------------------- */
enum { PMST_FONT_DISPLAY = 0, PMST_FONT_HEADING, PMST_FONT_BODY, PMST_FONT_SMALL, PMST_FONTS };  /* 58, 38, 32, 24 */
extern const int32_t pmst_font_px[PMST_FONTS];
typedef struct PmstGlyph {
    uint32_t cp;
    int16_t x, y, w, h, ox, oy, adv;
} PmstGlyph;
typedef struct PmstFont {
    int32_t px, height, ascent;
    int32_t aw, ah;
    uint8_t *alpha;                     /* aw x ah coverage */
    PmstGlyph *g;                       /* sorted by cp */
    int32_t ng;
} PmstFont;
/* the atlas image (0xAARRGGBB, alpha the coverage) and its cells JSON into f: 0, or -1 */
int pmst_font_load(PmstFont *f, const uint32_t *argb, int32_t w, int32_t h, const uint8_t *json, size_t n);
void pmst_font_free(PmstFont *f);
const PmstGlyph *pmst_glyph(const PmstFont *f, uint32_t cp);
/* code points from bytes */
size_t pmst_utf8(const char *s, uint32_t *out, size_t max);
size_t pmst_cp1252(const uint8_t *s, size_t n, uint32_t *out, size_t max);
size_t pmst_macroman(const uint8_t *s, size_t n, uint32_t *out, size_t max);
/* the width of a run (the sum of the advances, as GDI lays a line out) */
int32_t pmst_text_width(const PmstFont *f, const uint32_t *cp, size_t n);
/* DrawText's flags as used by Civ1RE */
#define PMST_LEFT 0x00u
#define PMST_CENTER 0x01u
#define PMST_RIGHT 0x02u
#define PMST_VCENTER 0x04u
#define PMST_SINGLE 0x20u
#define PMST_WORDBREAK 0x10u
/* the height of the text laid out in r's width (DT_CALCRECT): lines x the font's height; *widest the widest line */
int32_t pmst_text_measure(const PmstFont *f, const uint32_t *cp, size_t n, int32_t width, unsigned flags,
                          int32_t *widest);
/* draws into px (PMST_W wide), clipped to clip */
void pmst_text_draw(uint32_t *px, PmstRect clip, const PmstFont *f, PmstRect r, const uint32_t *cp, size_t n,
                    uint32_t colour, unsigned flags);

/* ---- the prepared art (pmst_assets.c) ------------------------------------------------------------------------- */
/* MODERN-17: after the required roles the optional art of the other title branches (the pack's roles slots-art and
 * custom-art, each a picture for the portrait frame, and fame, the Hall of Fame's 1280 x 800 backdrop); a page whose
 * art is missing shows the portrait panel's stone (the briefing frame for the Hall of Fame) */
enum { PMST_IMG_BIRTH = 0, PMST_IMG_MENU = 8, PMST_IMG_TITLE, PMST_IMG_BRIEFING, PMST_IMG_FITTED,
       PMST_IMG_DIFFICULTY = PMST_IMG_FITTED, PMST_IMG_PORTRAITS, PMST_IMG_PANORAMA, PMST_IMG_REQUIRED,
       PMST_IMG_UI_SLOTS = PMST_IMG_REQUIRED, PMST_IMG_UI_CUSTOM, PMST_IMG_UI_FAME, PMST_IMGS };
typedef struct PmstRaster {
    int32_t w, h;
    uint32_t *px;
} PmstRaster;
typedef struct PmstArt {
    PmstRaster img[PMST_IMGS];          /* birth-01..08, menu, title (premultiplied), briefing (1280 x 800 fitted);
                                           difficulty, portraits (as decoded); the Intro panorama (as decoded, freed
                                           once the strip is made) */
    uint32_t *strip;                    /* the Intro world, 2560 x 800 */
    uint32_t *arrived;                  /* the strip's right half: the arrived panorama the Intro's motion uses */
    PmstRaster panel;                   /* the 256 x 128 stone of the portrait panel */
    uint32_t *selection;                /* the menu stone mixed with STONE (the selection panels), 1280 x 800 */
    uint32_t *menu_base;                /* the title menu without its options and OK: background, title, panel */
    uint32_t *clear_order;              /* 64000 ranks of the 4 x 4 dissolve */
    PmstMotion motion[8], intro_motion;
    PmstFont font[PMST_FONTS];
    int heading_font;                   /* the setup headings' font (38 when all five fit, else 32) */
    int credit_font[PMST_CREDIT_COUNT]; /* each credit's font (58 when it fits 1040, else 38) */
    int step;                           /* the preparation's next step */
    int ready;                          /* 1 prepared, -1 failed */
    char why[160];
} PmstArt;
extern PmstArt pmst_art;
/* one step of the preparation from the pack (pmod_pack's startup section): 1 when ready, 0 more to do, -1 failed */
int pmst_art_step(void);
void pmst_art_free(void);
/* 1 when the pack has a startup section with every role and size the screens draw */
int pmst_art_available(void);
/* MODERN-18: a key or click in the Birth (pmst_view.c).  pmst_birth_press: 1 when it skips the Birth now (the world is
 * made: the core's Escape, once; *sent set), else 0, the press kept (*early set) while the Birth has not been skipped
 * or sent.  pmst_birth_release, at each poll: 1 when the kept press skips the Birth now that the core takes it (*sent
 * set, *early cleared); a kept press is dropped when the Birth's view went or the Birth was skipped. */
int pmst_birth_press(int scene_birth, int world_done, int skipped, int *sent, int *early);
int pmst_birth_release(int birth_view, int scene_birth, int world_done, int skipped, int *sent, int *early);
/* the sampler and fit of Civ1RE (exposed for the tests) */
uint32_t pmst_sample(const PmstRaster *r, double x, double y);
uint32_t pmst_mix(uint32_t a, uint32_t b, unsigned n);

/* ---- the screens (pmst_draw.c) --------------------------------------------------------------------------------- */
/* Civ1RE's control visual (civilization.c windows_control_visual): a button pressed on is focused (its turquoise
 * edge) and, while the pointer is inside it, pressed; an option pressed on is pressed while the pointer is inside */
typedef struct PmstControls {
    int32_t mx, my;                     /* the pointer in canvas pixels, -1 off */
    int pressed_option;                 /* the option held down with the pointer inside it, -1 none */
    int armed_button;                   /* the PMST_BTN_* pressed on, 0 none */
    int inside;                         /* the pointer inside the armed button */
    int focused;                        /* the window has the keyboard (the selected option's gold edge) */
} PmstControls;
enum { PMST_BTN_NONE = 0, PMST_BTN_TITLE_OK, PMST_BTN_BACK, PMST_BTN_OK };
enum { PMST_PAGE_DIFFICULTY = 0, PMST_PAGE_COMPETITION, PMST_PAGE_TRIBE, PMST_PAGE_TRIBE_NAME, PMST_PAGE_LEADER_NAME };
typedef struct PmstPage {
    int page;                           /* PMST_PAGE_* */
    int selected;                       /* the option shown selected */
    int count;                          /* the options */
    int competition;                    /* 0..4: 7..3 civilizations */
    int difficulty;                     /* 0..4 */
    int tribe;                          /* the chosen tribe id (name pages), 0 custom */
    int custom;
    uint32_t name[256];                 /* the name page's text */
    size_t name_n;
    size_t sel_a, sel_b;                /* its selection (code point indices) */
    size_t caret;
    int caret_on;                       /* the EDIT has the focus */
    uint64_t caret_ms;                  /* ms since the text last changed (the blink) */
} PmstPage;
void pmst_draw_intro(uint32_t *px, const PmstIntro *a);
void pmst_draw_menu(uint32_t *px, int selected, const PmstControls *v);
void pmst_draw_page(uint32_t *px, const PmstPage *p, const PmstControls *v);
void pmst_draw_birth(uint32_t *px, uint64_t elapsed_ms, const uint32_t *transition);
void pmst_draw_briefing(uint32_t *px, int tribe, const uint32_t *text, size_t n);
/* the briefing portrait's tribe id: Custom 0, else the human slot (g_humanPlayer) + 8 when its g_altCivSetMask bit is
 * set; chosen (the setup's pick) when the slot is out of range */
int pmst_briefing_tribe(int human, int alt_mask, int custom, int chosen);
/* the briefing portrait's outer rectangle, its 12-pixel gold frame included; the text starts below it at 315 */
PmstRect pmst_briefing_portrait_rect(void);
/* the title menu's base (pmst_assets.c calls it once) */
void pmst_draw_menu_base(uint32_t *px);
/* the labels */
const char *pmst_menu_label(int i);
const char *pmst_option_label(int page, int competition, int i);
int pmst_option_count(int page, int competition);
/* the tribe id of a tribe page option (0 Custom; civ_new_game_available_tribe_id) */
int pmst_tribe_of_option(int competition, int i);
/* the portrait slot of a tribe id (Civ1RE's portraits.png order; 14 Custom) */
int pmst_portrait_slot(int tribe);
/* the page's portrait: the tribe page's selected option's tribe, the name pages' chosen (0 when custom); -1 none */
int pmst_page_portrait(const PmstPage *p);
/* hits */
int pmst_menu_hit(int32_t x, int32_t y);                /* an option, -1 */
int pmst_page_hit(const PmstPage *p, int32_t x, int32_t y);
PmstRect pmst_button_rect(int id);
int pmst_button_enabled(const PmstPage *p, int id);     /* on a setup page */

/* ---- MODERN-17: the other title branches in the same language (docs/modern-civ1re-conformance.md) ------------- */
/* Customize World (the core's dialog 143): four groups of three choices, each group a label and three cells side
 * by side in the setup panel's content; Go Back is the dialog's Cancel, OK its OK */
#define PMST_CUSTOM_GROUPS 4
#define PMST_CUSTOM_ITEMS 3
#define PMST_CUSTOM_TOP 180             /* the first group's label */
#define PMST_CUSTOM_PITCH 104           /* a group */
#define PMST_CUSTOM_LABEL_H 30
#define PMST_CUSTOM_CELL_T 32           /* the cells below the label */
#define PMST_CUSTOM_CELL_H 36
typedef struct PmstCustom {
    int sel[PMST_CUSTOM_GROUPS];        /* the choice shown in each group, 0..2 */
    int focus;                          /* the group the keys move in */
} PmstCustom;
PmstRect pmst_custom_label_rect(int q);
PmstRect pmst_custom_cell(int q, int i);
int pmst_custom_hit(int32_t x, int32_t y);              /* 3q + i, -1 */
const char *pmst_custom_group_label(int q);
const char *pmst_custom_item_label(int q, int i);
void pmst_draw_custom(uint32_t *px, const PmstCustom *c, const PmstControls *v);

/* the Hall of Fame (the core's dialog 148 from the title): its entries (g_hallOfFame) in the fame backdrop's calm
 * block 375..905 x 150..704 */
#define PMST_FAME_ENTRIES 6
typedef struct PmstFameEntry {
    int score, difficulty, year, population;
    uint32_t leader[32], civ[32];
    size_t nleader, nciv;
} PmstFameEntry;
void pmst_draw_fame(uint32_t *px, const PmstFameEntry *e, int n);

/* the Load and Save pages (present/slots.h's chooser): ten slots in the setup panel, rows of 40 from 179, each the
 * leader and civilization at the left and the year at the right; Go Back cancels, OK chooses */
#define PMST_SLOTS 10
#define PMST_SLOT_TEXT 64
typedef struct PmstSlots {
    int save;                           /* 1 Save, 0 Load */
    int sel;
    uint32_t text[PMST_SLOTS][PMST_SLOT_TEXT];
    size_t ntext[PMST_SLOTS];
    uint32_t year[PMST_SLOTS][16];
    size_t nyear[PMST_SLOTS];
    char file[PMST_SLOTS][13];          /* "" an empty slot */
    char free_name[13];                 /* Save: the empty slots' file */
    int armed_row, armed_button;        /* the press: a row (-1 none), a button (PMST_BTN_*) */
    int32_t mx, my;
    int inside;
    uint8_t keys[256];
    uint64_t last_click;
    int last_row;
} PmstSlots;
PmstRect pmst_slot_rect(int i);
int pmst_slot_hit(int32_t x, int32_t y);
/* one event of the page (canvas points; now_ms for the double click): 1 chosen (name), -1 cancelled, 0 going on */
int pmst_slots_step(PmstSlots *s, int type, unsigned vk, int32_t x, int32_t y, uint64_t now_ms, char name[13]);
void pmst_draw_slots(uint32_t *px, const PmstSlots *s, int focused);

#endif /* CIV_PRESENT_MODERN_PMST_INT_H */
