/*
 * test_pmst.c - Modern's startup screens (MODERN-16, present/modern/pmst.h, docs/modern-civ1re-conformance.md): the
 * layout constants against the accepted Civ1RE Modern layout (GFX-039/043: the narrower panels, Go Back above OK at the
 * right, equal 160 x 42 faces, a 12-pixel gap and bottom padding, fifteen tribe rows to 599, the title menu's six rows
 * and its OK), the hits, the portrait following the tribe page's selection (civ_new_game_available_tribe_id and the
 * portraits.png order), the Intro's clock (twenty credits, the 61 s pan, the menu at tick 4389 = 73.15 s, the global
 * skip), the Birth's story clock, the text decoders and a font's widths, and the hand-off's quiet side: without the
 * screens shown, keys pass to the core unchanged, a point of their canvas is dropped and nothing is ever released.
 *
 * Usage: test_pmst <gamedata> <outdir>   (the arguments are not used)
 */
#include <stdio.h>
#include <string.h>

#include "../platform/w16/vm.h"      /* CIV_OBSERVER */
#include "../present/input.h"
#include "../present/modern/pmst.h"
#include "../present/modern/pmst_int.h"
#include "pdos_check.h"

static int rect_is(PmstRect r, int32_t l, int32_t t, int32_t rr, int32_t b)
{
    return r.l == l && r.t == t && r.r == rr && r.b == b;
}

int main(int argc, char **argv)
{
    PmstRect back, ok, r;
    PmstPage p;
    PmstIntro a;
    PmstStory s;
    uint64_t first, last;
    uint32_t cp[16];
    size_t n;
    int i, bad;
    (void)argc;
    (void)argv;

    /* ---- the layout (civ_modern_layout.h, GFX-039/043) ---- */
    back = pmst_button_rect(PMST_BTN_BACK);
    ok = pmst_button_rect(PMST_BTN_OK);
    CHECK(rect_is(back, 934, 607, 1094, 649) && rect_is(ok, 934, 661, 1094, 703),
          "Go Back 934,607..1094,649 above OK 934,661..1094,703");
    CHECK(back.r - back.l == 160 && ok.r - ok.l == 160 && back.b - back.t == 42 && ok.b - ok.t == 42,
          "equal 160 x 42 faces");
    CHECK(ok.t - back.b == 12 && PMST_SETUP_PANEL_B - ok.b == 12, "a 12-pixel gap and 12 pixels of bottom padding");
    CHECK(back.r == PMST_SETUP_CONTENT_R && ok.r == PMST_SETUP_CONTENT_R, "the faces right aligned to the content");
    CHECK(PMST_SETUP_PANEL_R - PMST_SETUP_PANEL_L == 420 && PMST_SETUP_CONTENT_R - PMST_SETUP_CONTENT_L == 380 &&
              PMST_SETUP_CONTENT_L - PMST_SETUP_PANEL_L == 20,
          "the setup panel 420 wide, its content 380 with 20-pixel insets");
    CHECK(PMST_MENU_PANEL_R - PMST_MENU_PANEL_L == 360 && (PMST_MENU_PANEL_L + PMST_MENU_PANEL_R) / 2 == 640,
          "the title menu 360 wide, centred");
    r = pmst_option_rect(14, 1);
    CHECK(r.t == 571 && r.b == 599, "fifteen tribe rows of 28 from 179 end at 599");
    r = pmst_option_rect(4, 0);
    CHECK(r.t == 339 && r.b == 379, "five option rows of 40 from 179");
    r = pmst_menu_item_rect(5);
    CHECK(r.t == 671 && r.b == 705 && pmst_button_rect(PMST_BTN_TITLE_OK).t == 713,
          "the menu's six rows of 34 from 501 above its OK at 713");
    CHECK(PMST_NAME_MAX == 31, "names of at most 31 characters");

    /* ---- the hits ---- */
    CHECK(pmst_menu_hit(640, 501) == 0 && pmst_menu_hit(640, 704) == 5 && pmst_menu_hit(640, 705) == -1 &&
              pmst_menu_hit(467, 520) == -1,
          "the menu's rows hit within their rectangles");
    memset(&p, 0, sizeof p);
    p.page = PMST_PAGE_TRIBE;
    p.competition = 0;
    p.count = pmst_option_count(PMST_PAGE_TRIBE, 0);
    CHECK(p.count == 15 && pmst_option_count(PMST_PAGE_TRIBE, 4) == 7 && pmst_option_count(PMST_PAGE_DIFFICULTY, 0) == 5,
          "Custom and two tribes per civilization (15 for 7, 7 for 3)");
    CHECK(pmst_page_hit(&p, 720, 179) == 0 && pmst_page_hit(&p, 720, 598) == 14 && pmst_page_hit(&p, 720, 599) == -1,
          "the tribe rows hit at their pitch");
    CHECK(pmst_button_enabled(&p, PMST_BTN_BACK) && pmst_button_enabled(&p, PMST_BTN_OK), "Back and OK on the tribes");
    p.page = PMST_PAGE_DIFFICULTY;
    CHECK(!pmst_button_enabled(&p, PMST_BTN_BACK), "no Go Back on the first page");
    p.page = PMST_PAGE_LEADER_NAME;
    p.name_n = 0;
    CHECK(!pmst_button_enabled(&p, PMST_BTN_OK), "OK disabled for an empty name");
    p.name_n = 6;
    CHECK(pmst_button_enabled(&p, PMST_BTN_OK), "OK enabled for a name");

    /* ---- the portrait follows the selection (civ_new_game_available_tribe_id, portraits.png) ---- */
    memset(&p, 0, sizeof p);
    p.page = PMST_PAGE_TRIBE;
    p.competition = 0;
    p.count = 15;
    bad = 0;
    for (i = 0; i < 15; i++) {
        static const int want[15] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15};
        p.selected = i;
        bad += pmst_page_portrait(&p) != want[i];
    }
    CHECK(bad == 0, "7 civilizations: Custom, the tribes 1..7, then 9..15 as the selection moves");
    p.competition = 4;                  /* 3 civilizations: Custom, 1..3, 9..11 */
    p.selected = 3;
    CHECK(pmst_page_portrait(&p) == 3, "3 civilizations: the third row is tribe 3");
    p.selected = 4;
    CHECK(pmst_page_portrait(&p) == 9, "3 civilizations: the fourth row is tribe 9");
    CHECK(strcmp(pmst_option_label(PMST_PAGE_TRIBE, 0, 0), "Custom") == 0 &&
              strcmp(pmst_option_label(PMST_PAGE_TRIBE, 0, 1), "Roman") == 0 &&
              strcmp(pmst_option_label(PMST_PAGE_TRIBE, 0, 14), "Mongol") == 0,
          "the rows' labels: Custom, Roman .. Mongol");
    CHECK(pmst_portrait_slot(1) == 0 && pmst_portrait_slot(7) == 6 && pmst_portrait_slot(9) == 7 &&
              pmst_portrait_slot(15) == 13 && pmst_portrait_slot(0) == 14,
          "the portrait slots: 1..7, 9..15, then Custom");
    p.page = PMST_PAGE_LEADER_NAME;
    p.tribe = 5;
    p.custom = 0;
    CHECK(pmst_page_portrait(&p) == 5, "a name page shows the chosen tribe's ruler");
    p.custom = 1;
    CHECK(pmst_page_portrait(&p) == 0, "a custom tribe's name pages show the Custom portrait");
    p.page = PMST_PAGE_COMPETITION;
    CHECK(pmst_page_portrait(&p) == -1, "no ruler portrait on the competition page");
    /* MODERN-17: the briefing frame shows the human tribe's ruler, from the core's own slot and alternate bit */
    CHECK(pmst_briefing_tribe(1, 0, 0, 1) == 1, "the briefing: slot 1, no alternate bit: the Romans (Caesar)");
    CHECK(pmst_briefing_tribe(1, 1 << 1, 0, 1) == 9, "the briefing: slot 1 with its alternate bit: the Russians");
    CHECK(pmst_briefing_tribe(7, 1 << 7, 0, 3) == 15 && pmst_briefing_tribe(3, 1 << 7, 0, 3) == 3,
          "the briefing: only the human slot's bit counts");
    CHECK(pmst_briefing_tribe(4, 0, 0, 12) == 4, "the briefing follows the core's slot, not the setup's pick");
    CHECK(pmst_briefing_tribe(2, 1 << 2, 1, 0) == 0, "the briefing: a Custom tribe shows the Custom portrait");
    CHECK(pmst_briefing_tribe(-1, 0, 0, 11) == 11 && pmst_briefing_tribe(0, 0, 0, 8) == 0,
          "the briefing: an unreadable slot falls back to the setup's pick");
    CHECK(pmst_portrait_slot(pmst_briefing_tribe(1, 0, 0, 1)) == 0, "the Romans' ruler is portraits.png's first slot");
    {
        PmstRect f = pmst_briefing_portrait_rect();
        int iw = f.r - f.l - 24, ih = f.b - f.t - 24;
        CHECK(f.l + f.r >= 1279 && f.l + f.r <= 1281, "the framed ruler is centred");
        CHECK(f.b <= 315 - 16 && f.t >= 60, "the framed ruler sits between the outer frame and the text (315)");
        CHECK(iw * 337 >= ih * 300 && iw * 337 <= ih * 308, "the ruler's opening has the portraits' shape (304 x 337)");
    }

    /* ---- the Intro's clock (civ_startup_animation.h) ---- */
    CHECK(PMST_PAN_END == 3660u && PMST_TRANSITION == 3767u && PMST_TITLE == 3836u && PMST_CLEAR == 4264u &&
              PMST_MENU == 4389u,
          "the timeline: pan 3660, transition 3767, title 3836, clear 4264, menu 4389");
    pmst_intro_at(0, 0, &a);
    CHECK(a.tick == 0 && a.phase == PMST_PHASE_PANORAMA && a.background_x == 0 && pmst_intro_credit(&a) == 20,
          "the start: the panorama's left, no credit in the lead-in");
    pmst_intro_at(1000, 0, &a);
    CHECK(a.tick == 60 && pmst_intro_credit(&a) == 0, "1 s: the first credit");
    pmst_intro_at(3750, 0, &a);         /* tick 225 = 60 + 165: the slot's blank */
    CHECK(a.tick == 225 && pmst_intro_credit(&a) == 20, "a slot's last 15 ticks are blank");
    pmst_intro_at(4000, 0, &a);
    CHECK(pmst_intro_credit(&a) == 1, "4 s: the second credit");
    pmst_intro_at(60000, 0, &a);
    CHECK(a.tick == 3600 && pmst_intro_credit(&a) == 19 && a.background_x == 629, "60 s: the twentieth credit");
    pmst_intro_at(61000, 0, &a);
    CHECK(a.tick == 3660 && a.background_x == 640 && pmst_intro_credit(&a) == 20, "61 s: the pan arrived");
    pmst_intro_at(3836u * 1000u / 60u + 1u, 0, &a);
    CHECK(a.phase == PMST_PHASE_TITLE, "the title from tick 3836");
    pmst_intro_at(73150, 0, &a);
    CHECK(a.tick == 4389 && a.phase == PMST_PHASE_MENU, "73.15 s: the menu");
    pmst_intro_at(500, 1, &a);
    CHECK(a.tick == 4389 && a.phase == PMST_PHASE_MENU && a.background_x == 640, "the global skip: the menu at once");

    /* ---- the Birth's story clock (civ_creation_story.c) ---- */
    pmst_story_at(0, &s);
    CHECK(s.tick == 1000 && s.picture == 0 && s.brightness == 0 && !s.complete, "the story starts dark at tick 1000");
    pmst_story_at(2000, &s);            /* tick 1120 */
    CHECK(s.picture == 0 && s.brightness == 40 && s.text_visible && s.line == 0, "2 s: the first scene lit, its text");
    pmst_story_at(PMST_STORY_DURATION_MS, &s);
    CHECK(s.complete, "the story's end");
    CHECK(pmst_story_cycle_window(0, &first, &last) && first == 1333334u && last == 11666667u &&
              !pmst_story_cycle_window(8, &first, &last),
          "the first picture's motion window (ticks 80..700, rounded up)");

    /* ---- the text ---- */
    n = pmst_utf8("B\xc3\x9c\xc4\x9e", cp, 16);
    CHECK(n == 3 && cp[0] == 'B' && cp[1] == 0xDCu && cp[2] == 0x11Eu, "UTF-8: the credits' Turkish letters");
    {
        static const uint8_t win[3] = {0x80u, 0xE9u, 0x9Cu};
        static const uint8_t mac[3] = {0x80u, 0x8Eu, 0xD5u};
        n = pmst_cp1252(win, 3, cp, 16);
        CHECK(n == 3 && cp[0] == 0x20ACu && cp[1] == 0xE9u && cp[2] == 0x153u, "Windows-1252");
        n = pmst_macroman(mac, 3, cp, 16);
        CHECK(n == 3 && cp[0] == 0xC4u && cp[1] == 0xE9u && cp[2] == 0x2019u, "Mac Roman (the Birth's captions)");
    }
    {
        static const char cells[] = "{\"face\":\"Georgia\",\"px\":24,\"height\":10,\"ascent\":8,"
                                    "\"glyphs\":[[66,4,0,4,10,0,0,7],[65,0,0,4,10,0,0,6],[32,0,0,0,0,0,0,3]]}";
        static uint32_t atlas[8 * 10];
        PmstFont f;
        static const uint32_t ab[4] = {'A', ' ', 'B', 'C'};
        int32_t widest = 0;
        for (i = 0; i < 80; i++) {
            atlas[i] = 0xFFFFFFFFu;
        }
        CHECK(pmst_font_load(&f, atlas, 8, 10, (const uint8_t *)cells, sizeof cells - 1u) == 0 && f.ng == 3 &&
                  f.g[0].cp == 32u && f.g[2].cp == 66u,
              "a font's cells, sorted by code point");
        CHECK(pmst_text_width(&f, ab, 3) == 16 && pmst_text_width(&f, ab, 4) == 16,
              "a run's width is its advances (a missing glyph adds nothing)");
        CHECK(pmst_text_measure(&f, ab, 3, 9, PMST_WORDBREAK, &widest) == 20 && widest == 7,
              "a word break in a narrow rectangle: two lines");
        pmst_font_free(&f);
    }

    /* ---- MODERN-17: Customize World's page (pmst_draw.c): four groups of three in the setup panel ---- */
    {
        int q, k, good = 1;
        for (q = 0; q < PMST_CUSTOM_GROUPS; q++) {
            PmstRect lab = pmst_custom_label_rect(q);
            for (k = 0; k < PMST_CUSTOM_ITEMS; k++) {
                PmstRect c = pmst_custom_cell(q, k);
                if (c.l < PMST_SETUP_CONTENT_L || c.r > PMST_SETUP_CONTENT_R || c.t < lab.b || c.b > PMST_SETUP_PANEL_B ||
                    c.b > pmst_button_rect(PMST_BTN_BACK).t ||
                    pmst_custom_hit((c.l + c.r) / 2, (c.t + c.b) / 2) != 3 * q + k ||
                    pmst_custom_item_label(q, k) == NULL)
                    good = 0;
                if (k > 0 && pmst_custom_cell(q, k - 1).r > c.l) good = 0;
            }
            if (q > 0 && pmst_custom_cell(q - 1, 0).b > lab.t) good = 0;
            if (pmst_custom_group_label(q) == NULL) good = 0;
        }
        CHECK(good, "Customize World: twelve cells inside the content, above Go Back, each its own hit");
        CHECK(pmst_custom_hit(PMST_SETUP_CONTENT_L - 1, 200) == -1 && pmst_custom_hit(900, 100) == -1,
              "Customize World: outside the cells no hit");
        CHECK(strcmp(pmst_custom_group_label(0), "Land Mass") == 0 && strcmp(pmst_custom_item_label(3, 2), "5 billion") == 0,
              "Customize World: the core's four questions and their three answers");
    }

    /* ---- MODERN-17: the Load and Save pages' input (pmst_slots.c) ---- */
    {
        PmstSlots sl;
        char name[13];
        PmstRect row3 = pmst_slot_rect(3), okr = pmst_button_rect(PMST_BTN_OK), backr = pmst_button_rect(PMST_BTN_BACK);
        memset(&sl, 0, sizeof sl);
        sl.armed_row = sl.last_row = -1;
        memcpy(sl.file[0], "CIVIL0.SAV", 11);
        memcpy(sl.file[3], "CIVIL3.SAV", 11);
        CHECK(pmst_slot_rect(0).t == 179 && pmst_slot_rect(9).b == 579 && row3.l == PMST_SETUP_CONTENT_L &&
                  row3.r == PMST_SETUP_CONTENT_R && pmst_slot_rect(9).b < backr.t,
              "slots: ten rows of 40 from 179, above Go Back");
        CHECK(pmst_slots_step(&sl, HOST_EV_KEYDOWN, 0x26u, -1, -1, 0, name) == 0 && sl.sel == 9,
              "slots: Up from the first row goes round to the last");
        (void)pmst_slots_step(&sl, HOST_EV_KEYUP, 0x26u, -1, -1, 0, name);
        CHECK(pmst_slots_step(&sl, HOST_EV_KEYDOWN, 0x0Du, -1, -1, 0, name) == 0,
              "slots: Load: Enter on an empty slot keeps the page (OK disabled)");
        (void)pmst_slots_step(&sl, HOST_EV_KEYUP, 0x0Du, -1, -1, 0, name);
        (void)pmst_slots_step(&sl, HOST_EV_LBUTTONDOWN, 0, row3.l + 5, row3.t + 5, 1000, name);
        CHECK(pmst_slots_step(&sl, HOST_EV_LBUTTONUP, 0, row3.l + 5, row3.t + 5, 1000, name) == 0 && sl.sel == 3,
              "slots: a click selects a row");
        (void)pmst_slots_step(&sl, HOST_EV_LBUTTONDOWN, 0, row3.l + 5, row3.t + 5, 1200, name);
        CHECK(pmst_slots_step(&sl, HOST_EV_LBUTTONUP, 0, row3.l + 5, row3.t + 5, 1200, name) == 1 &&
                  strcmp(name, "CIVIL3.SAV") == 0,
              "slots: a double click chooses it");
        (void)pmst_slots_step(&sl, HOST_EV_LBUTTONDOWN, 0, okr.l + 3, okr.t + 3, 5000, name);
        CHECK(pmst_slots_step(&sl, HOST_EV_LBUTTONUP, 0, okr.r + 30, okr.t + 3, 5000, name) == 0,
              "slots: a press on OK released elsewhere does nothing");
        (void)pmst_slots_step(&sl, HOST_EV_LBUTTONDOWN, 0, okr.l + 3, okr.t + 3, 6000, name);
        CHECK(pmst_slots_step(&sl, HOST_EV_LBUTTONUP, 0, okr.l + 3, okr.t + 3, 6000, name) == 1 &&
                  strcmp(name, "CIVIL3.SAV") == 0,
              "slots: OK chooses the selection");
        (void)pmst_slots_step(&sl, HOST_EV_LBUTTONDOWN, 0, backr.l + 3, backr.t + 3, 7000, name);
        CHECK(pmst_slots_step(&sl, HOST_EV_LBUTTONUP, 0, backr.l + 3, backr.t + 3, 7000, name) == -1,
              "slots: Go Back cancels");
        CHECK(pmst_slots_step(&sl, HOST_EV_KEYDOWN, 0x1Bu, -1, -1, 8000, name) == -1, "slots: Escape cancels");
        sl.save = 1;
        memcpy(sl.free_name, "CIVIL1.SAV", 11);
        sl.sel = 1;
        (void)pmst_slots_step(&sl, HOST_EV_KEYUP, 0x0Du, -1, -1, 0, name);
        CHECK(pmst_slots_step(&sl, HOST_EV_KEYDOWN, 0x0Du, -1, -1, 9000, name) == 1 && strcmp(name, "CIVIL1.SAV") == 0,
              "slots: Save: an empty slot gives the first free CIVILn.SAV");
        CHECK(pmst_slots_step(&sl, HOST_EV_KEYDOWN, 0x0Du, -1, -1, 9100, name) == 0, "slots: a held Enter chooses once");
    }

    /* ---- MODERN-18: a press in the Birth before its world is made is kept, and skips the Birth once the core takes it */
    {
        int sent = 0, early = 0, k, rel = 0;
        CHECK(pmst_birth_press(1, 0, 0, &sent, &early) == 0 && early == 1 && sent == 0,
              "Birth: a press while the world is made is kept, nothing sent");
        CHECK(pmst_birth_release(1, 1, 0, 0, &sent, &early) == 0 && early == 1,
              "Birth: the kept press waits while the world is still being made");
        CHECK(pmst_birth_release(1, 1, 1, 0, &sent, &early) == 1 && early == 0 && sent == 1,
              "Birth: the world made: the kept press skips the Birth, once");
        for (k = 0; k < 4; k++) {
            rel += pmst_birth_release(1, 1, 1, 0, &sent, &early);
        }
        CHECK(rel == 0 && pmst_birth_press(1, 1, 0, &sent, &early) == 0 && early == 0,
              "Birth: no second skip, and no press kept after it");
        sent = 0;
        early = 0;
        CHECK(pmst_birth_press(1, 1, 0, &sent, &early) == 1 && sent == 1 && early == 0,
              "Birth: a press once the world is made skips at once");
        sent = 0;
        early = 0;
        (void)pmst_birth_press(1, 0, 0, &sent, &early);
        CHECK(pmst_birth_release(0, 1, 1, 0, &sent, &early) == 0 && early == 0 && sent == 0,
              "Birth: a kept press is dropped when the Birth's view went");
        (void)pmst_birth_press(1, 0, 0, &sent, &early);
        CHECK(pmst_birth_release(1, 1, 1, 1, &sent, &early) == 0 && early == 0,
              "Birth: a kept press is dropped when the Birth was skipped already");
        CHECK(pmst_birth_press(0, 0, 1, &sent, &early) == 0 && early == 0, "Birth: no press kept after a skip");
    }

    /* ---- the hand-off's quiet side (pmst_view.c): nothing shown, nothing taken, nothing released ---- */
    pmst_reset();
    pmst_advance(1000000u);
    CHECK(!pmst_shown() && !pmst_take_switch(), "without a pack: no screen");
    {
        HostEvent e, out[PI_MAX_OUT];
        memset(&e, 0, sizeof e);
        e.type = HOST_EV_KEYDOWN;
        e.vk = 0x0Du;
        e.ch = 0x800Du;
        CHECK(!pmst_input_owned(&e), "a key is not the screens' while none is shown");
#if CIV_OBSERVER                        /* without the observer there is no filter stage (host_sync.c posts all) */
        e.frame = PI_FRAME_MODERN;
        CHECK(pmst_input_filter(&e, out, PI_MAX_OUT) == 1 && out[0].frame == 0 && out[0].vk == 0x0Du,
              "a key stamped for the screens passes to the core once they went");
        e.type = HOST_EV_LBUTTONDOWN;
        e.x = 700;
        e.y = 400;
        CHECK(pmst_input_filter(&e, out, PI_MAX_OUT) == 0, "a point of their canvas is dropped");
#endif
        CHECK(pmst_input_release(out, PI_MAX_OUT) == 0, "nothing is released without the player's choice");
        /* MODERN-17: without the art no slot page is opened (the host's chooser), and a key is noted only */
        CHECK(pmst_slots_pending() == 0 && pmst_slots_open() == 0 && !pmst_slots_live(),
              "no Modern slot page without its art");
        e.type = HOST_EV_KEYDOWN;
        e.vk = 0x41u;
        pmst_note_input(&e);
        CHECK(!pmst_shown() && pmst_input_release(out, PI_MAX_OUT) == 0, "a noted key posts nothing");
        e.type = HOST_EV_KEYUP;
        CHECK(pmst_slots_key_filter(&e) == 0, "a key the slot page never took is not filtered");
    }
    return pdos_check_finish("test_pmst");
}
