/*
 * pmst_slots.c - the Modern Load and Save pages (MODERN-17; pmst_int.h, docs/modern-civ1re-conformance.md).
 *
 * The core's two game choosers (Load a Saved Game, LoadGameFromFileDialog's call at 11E0:0802; Save Game,
 * SaveGameAsDialog's ShowSaveFileDialog at 1198:0178) reach the host's file chooser (present/slots.h).  While the
 * Modern startup screens can show, present/slots.c gives them to this page in place of the host's chooser, as the
 * DOS, Amiga, Atari ST and SNES graphics give them to their own slot screens: the ten newest .SAV files, each
 * described from its header (pdos_scn_slots.h), in the setup pages' panel (Civ1RE's language: rows of 40 from 179,
 * the selection SELECTED with a gold edge while the window has the keyboard, Go Back above OK at the right).
 *
 * This file holds the page's pure part: its geometry and its input.  Up and Down move round, Home and Page Up to the
 * first row, End and Page Down to the last; Enter or Space chooses, Escape cancels; a click selects a row, a double
 * click or OK chooses it, Go Back cancels.  Load: an empty slot cannot be chosen (OK disabled).  Save: an empty slot
 * gives the first free CIVILn.SAV, a used one its file.  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "modern/pmst_int.h"

#define DOUBLE_MS 500u                  /* a double click (GetDoubleClickTime's default) */

PmstRect pmst_slot_rect(int i)
{
    PmstRect r;
    r.l = PMST_SETUP_CONTENT_L;
    r.r = PMST_SETUP_CONTENT_R;
    r.t = PMST_OPTION_TOP + i * PMST_OPTION_H;
    r.b = r.t + PMST_OPTION_H;
    return r;
}

int pmst_slot_hit(int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < PMST_SLOTS; i++) {
        if (pmst_contains(pmst_slot_rect(i), x, y)) {
            return i;
        }
    }
    return -1;
}

static int choose(const PmstSlots *s, char name[13])
{
    if (s->sel < 0 || s->sel >= PMST_SLOTS) {
        return 0;
    }
    if (s->file[s->sel][0] != '\0') {
        memcpy(name, s->file[s->sel], 13);
    } else if (s->save && s->free_name[0] != '\0') {
        memcpy(name, s->free_name, 13);
    } else {
        return 0;                       /* OK is disabled on an empty Load slot: the page stays */
    }
    name[12] = '\0';
    return 1;
}

int pmst_slots_step(PmstSlots *s, int type, unsigned vk, int32_t x, int32_t y, uint64_t now_ms, char name[13])
{
    int repeat, b;
    vk &= 255u;
    switch (type) {
    case HOST_EV_KEYUP:
        s->keys[vk] = 0;
        return 0;
    case HOST_EV_KEYDOWN:
        repeat = s->keys[vk];
        s->keys[vk] = 1;
        if (vk == 0x26u || vk == 0x25u) {               /* Up, Left: the previous, round */
            s->sel = s->sel <= 0 ? PMST_SLOTS - 1 : s->sel - 1;
        } else if (vk == 0x28u || vk == 0x27u) {        /* Down, Right: the next, round */
            s->sel = (s->sel + 1) % PMST_SLOTS;
        } else if (vk == 0x24u || vk == 0x21u) {        /* Home, Page Up */
            s->sel = 0;
        } else if (vk == 0x23u || vk == 0x22u) {        /* End, Page Down */
            s->sel = PMST_SLOTS - 1;
        } else if (!repeat && (vk == 0x0Du || vk == 0x20u)) {
            return choose(s, name);
        } else if (!repeat && vk == 0x1Bu) {
            return -1;
        }
        return 0;
    case HOST_EV_LBUTTONDOWN:
        s->mx = x;
        s->my = y;
        s->armed_row = -1;
        s->armed_button = PMST_BTN_NONE;
        for (b = PMST_BTN_BACK; b <= PMST_BTN_OK; b++) {
            if (pmst_contains(pmst_button_rect(b), x, y)) {
                s->armed_button = b;
            }
        }
        if (s->armed_button == PMST_BTN_NONE) {
            s->armed_row = pmst_slot_hit(x, y);
        }
        s->inside = s->armed_button != PMST_BTN_NONE;
        return 0;
    case HOST_EV_MOUSEMOVE:
        s->mx = x;
        s->my = y;
        s->inside = s->armed_button != PMST_BTN_NONE && pmst_contains(pmst_button_rect(s->armed_button), x, y);
        return 0;
    case HOST_EV_LBUTTONUP: {
        int button = s->armed_button, row = s->armed_row, r = 0;
        s->mx = x;
        s->my = y;
        s->armed_button = PMST_BTN_NONE;
        s->armed_row = -1;
        s->inside = 0;
        if (button != PMST_BTN_NONE && pmst_contains(pmst_button_rect(button), x, y)) {
            return button == PMST_BTN_BACK ? -1 : choose(s, name);
        }
        if (row >= 0 && pmst_slot_hit(x, y) == row) {
            int dbl = s->last_row == row && now_ms - s->last_click < DOUBLE_MS;
            s->sel = row;
            if (dbl) {
                s->last_row = -1;
                r = choose(s, name);
            } else {
                s->last_row = row;
                s->last_click = now_ms;
            }
        }
        return r;
    }
    default:
        return 0;
    }
}
