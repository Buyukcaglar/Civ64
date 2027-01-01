/*
 * pmst_clock.c - the Modern startup screens' clocks and layout rectangles (MODERN-16; pmst_int.h).
 *
 * The Intro's timeline is Civ1RE's Modern one (civ_startup_animation.c derive_state with modern_timeline): 60 ticks
 * a second from the Intro's start, the pan 640 * tick / PAN_END, the title from TITLE and the menu at MENU; the
 * ordinary skip ends the Intro at the menu (civ_startup_animation_finish, the global skip).  The Birth's story clock
 * is civ_creation_story.c's (the original Data124 records' ticks).  Presentation time only: nothing here reads or
 * advances the core.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>

#include "modern/pmst_int.h"

/* ---- the layout (civ_modern_layout.h CIV_MODERN_LAYOUT_MENU_ITEM_RECT, _OPTION_RECT) ------------------------- */
PmstRect pmst_menu_item_rect(int i)
{
    PmstRect r;
    r.l = PMST_MENU_ITEM_L;
    r.r = PMST_MENU_ITEM_R;
    r.t = PMST_MENU_ITEM_TOP + i * PMST_MENU_ITEM_H;
    r.b = r.t + PMST_MENU_ITEM_H;
    return r;
}

PmstRect pmst_option_rect(int i, int tribe_page)
{
    PmstRect r;
    int32_t pitch = tribe_page ? PMST_TRIBE_OPTION_H : PMST_OPTION_H;
    r.l = PMST_SETUP_CONTENT_L;
    r.r = PMST_SETUP_CONTENT_R;
    r.t = PMST_OPTION_TOP + i * pitch;
    r.b = r.t + pitch;
    return r;
}

int pmst_contains(PmstRect r, int32_t x, int32_t y)
{
    return x >= r.l && x < r.r && y >= r.t && y < r.b;
}

/* ---- the Intro ------------------------------------------------------------------------------------------------- */
void pmst_intro_at(uint64_t ms, int skipped, PmstIntro *out)
{
    uint64_t tick = ms * 60u / 1000u;   /* civ_startup_ms_to_ticks */
    uint64_t position;
    if (skipped || tick >= PMST_MENU) {
        tick = PMST_MENU;
    }
    position = tick * 640u / PMST_PAN_END;
    out->tick = (uint32_t)tick;
    out->background_x = (int32_t)(position > 640u ? 640u : position);
    out->phase = tick >= PMST_MENU ? PMST_PHASE_MENU : tick >= PMST_TITLE ? PMST_PHASE_TITLE : PMST_PHASE_PANORAMA;
}

int pmst_intro_credit(const PmstIntro *a)
{
    uint32_t at;
    if (a->phase != PMST_PHASE_PANORAMA || a->tick < PMST_CREDIT_START) {
        return PMST_CREDIT_COUNT;
    }
    at = a->tick - PMST_CREDIT_START;
    if (at / PMST_CREDIT_SLOT >= (uint32_t)PMST_CREDIT_COUNT || at % PMST_CREDIT_SLOT >= PMST_CREDIT_VISIBLE) {
        return PMST_CREDIT_COUNT;
    }
    return (int)(at / PMST_CREDIT_SLOT);
}

/* ---- the Birth (civ_creation_story.c) -------------------------------------------------------------------------- */
static const uint16_t k_scene[8] = {1000, 1800, 2600, 4400, 5600, 7000, 8800, 11000};
static const uint16_t k_fade_out[8] = {1700, 2500, 4300, 5500, 6900, 8700, 10900, 11400};
static const uint16_t k_text[44] = {
    1100, 1300, 1500, 1900, 2100, 2300, 2700, 2900, 3100, 3300, 3500,
    3700, 3900, 4100, 4500, 4700, 4900, 5100, 5300, 5700, 5900, 6100,
    6300, 6500, 6700, 7100, 7300, 7500, 7700, 7900, 8100, 8300, 8500,
    8900, 9100, 9300, 9500, 9700, 9900, 10100, 10300, 10500, 10700, 11100};

void pmst_story_at(uint64_t elapsed_ms, PmstStory *s)
{
    int i;
    uint32_t delta;
    s->complete = elapsed_ms >= PMST_STORY_DURATION_MS;
    s->tick = s->complete ? 11501u : PMST_STORY_INITIAL + (uint32_t)(elapsed_ms * 60u / 1000u);
    s->picture = 0;
    s->line = 0;
    s->text_visible = 0;
    for (i = 1; i < 8; i++) {
        if (s->tick >= k_scene[i]) {
            s->picture = i;
        }
    }
    for (i = 0; i < 44; i++) {
        if (s->tick >= k_text[i]) {
            uint32_t duration = i == 43 ? 280u : 180u;
            s->line = i;
            s->text_visible = s->tick < (uint32_t)k_text[i] + duration;
        }
    }
    /* the source's fades: forty steps of two ticks up from the scene's tick and down from its fade-out tick */
    delta = s->tick - k_scene[s->picture];
    s->brightness = delta < 80u ? delta / 2u : 40u;
    if (s->tick >= k_fade_out[s->picture]) {
        delta = s->tick - k_fade_out[s->picture];
        s->brightness = delta < 80u ? 40u - delta / 2u : 0u;
    }
}

int pmst_story_cycle_window(int picture, uint64_t *first_us, uint64_t *last_us)
{
    uint64_t first, last;
    if (picture < 0 || picture >= 8) {
        return 0;
    }
    first = (uint64_t)k_scene[picture] + 2u * 40u - PMST_STORY_INITIAL;
    last = (uint64_t)k_fade_out[picture] - PMST_STORY_INITIAL;
    *first_us = (first * 1000000u + 59u) / 60u;
    *last_us = (last * 1000000u + 59u) / 60u;
    return 1;
}
