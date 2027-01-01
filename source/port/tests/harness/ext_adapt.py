"""ext_adapt.py - the extension's 7.8 harness mode for I7 (claude/port/docs/verify/ext-d1-draft-A.md
12.4, 13.4; extension D3b2): the player's chords change nothing the core receives.

    C:/Python314/python -B ext_adapt.py [Checked] [--representative]

Two runs of gate3b's S3 (new-game.script, 72,000 ms, its checkpoints after-worldgen 11E0:01B2,
after-setup 10E8:1290, turn 1088:000F, space 11F0:0EEA), both in host form through `--host-input` (the
7.8 mode: the arrival stage at the lines' times, the filter stage at the game's input-taking syncs,
W16_TIMING_SCRIPT) with `--dos-data build\\dosdata --core-input-log 1`:
  plain   new-game.script converted line for line: `keydown VK SCAN CH` -> `hkey down VK SCAN ch CH`,
          `keyup VK SCAN` -> `hkey up VK SCAN`, `char CH` -> `hchar CH`; the `hwnd` lines are dropped
          (host input has no window: the queue gives it to the focus window, as civ64's does);
  chords  the same lines with the player's chords inserted (lines 10 ms apart): Ctrl+Shift+Backspace
          (with a Backspace auto-repeat) during the intro (5,000 and 15,000 ms), during world creation
          and Birth (23,000 ms; 23,900 ms, just before the key that skips Birth), in the leader-name
          EDIT control between two typed letters (32,310 ms) and in play (59,000 ms); Alt+Enter during
          the intro (10,000 ms) and in play (50,000 ms).
Compared: coreinput.log (every message the syncs posted, with its virtual time), run.log's `frame `,
`snapshot ` and `result ` lines, the whole events.log and the exit status; the first differing line
is printed.  Asserted besides: both runs reach every S3 checkpoint (turns 1 to 5 and the four
Spaces); the after-setup snapshot holds the typed leader name "Augustus" in both (the name text is
unchanged); the chord run's hostinput.log shows every chord line with `events 0` and its profile
chords with `cmd profile`, and its profiles.log `refused 0`, `switches >= 1` and switches + pending +
withdrawn == requests (so the intro reaches the title menu at the same virtual time: no chord
skipped it).  Area C adds DOS-form scripts (C.15.4).
Extension M (ext-d1-draft-D.md 16.5; the map zoom, Windows profile) adds three S3 runs in host form
at --host-size 1920x1440 (the 640x480 game screen at k = 3) with --presented 1:
  zoomkeys  the plain lines with the zoom chords (Ctrl+Shift+Plus, Minus, 0, main row and keypad,
            some with an auto-repeat) in the intro, in world creation and in play, and the wheel
            (hwheel) over the map (+120, -240) and elsewhere: compared with `plain` as `chords` is;
            every chord and wheel line `events 0`, a zoom command for each chord press without the
            repeat and for each wheel line over the map, none elsewhere; the layer drawn (extension UX4b:
            also Ctrl+Shift+Home in play, the gray key and the keypad's, the latter with an auto-repeat);
  ring      --zoom -1: in turn 2 a left click on a ring square (press and release at the same
            virtual time, so FlushInputEvents meets the queued release: Open D8), a click in view at
            -1, `zoom +1`, a click in view at +1; after the S3 lines plain `=`, `-` and `0`;
  ringref   no zoom: the clicks the ring run posted, made at the same times on the same virtual-
            screen points (a move and the press for the ring click), and the same plain keys.
Compared: ring with ringref (coreinput.log, run.log, events.log with the small-map branch's marks,
exit status).  Asserted besides: the
ring run translated one ring press (presentation-diag.log `ring_press 1 ring_refused 0`) and posted
the move, the press and the release at one point, then the in-view clicks; the plain keys reached the
game (their lines put events into the ring and coreinput.log has their WM_KEYDOWN).  The ring point
comes from zoomkeys' presentation-diag.log (the map client) with the -1 layer centred on the view.
Extension D6d (16.5 in the DOS profile): the same in the DOS profile, which the profile chord at 40,000 ms (turn 1,
in play: the A frame from then on; the intro, the menus and the setup stay in the Windows profile, whose host forms
the S3 lines are) makes visible:
  zoomkeys-dos  zoomkeys' lines and the chord: equals `plain`; every zoom chord and wheel line `events 0` with its
                command (the wheel over the map in the DOS layer), the profile chord `cmd profile`; profiles.log one
                switch, refused 0; the layer drawn in DOS shows (presented.log `profile dos` with the zoom fields);
  ring-dos      ring's lines and the chord at --zoom -1: equals `ringref-dos` (the ring click at 59,400 ms on the
                DOS layer's ring gives the small-map click); ring_press 1, ring_refused 0; the DOS layer drawn.
                Extension D6f: `=` at 69,000 ms opens the core's MenuZ box of dialog 136 (69,002 ms), which the DOS
                profile now shows as the DOS menu box on the A canvas (decision 1); that box finds no item key for
                `-` or `0` (R:1D05:03FD..03DC; none: back to its loop at R:1D05:03C1), so the filter consumes both
                (adapt.log `I-menu/key`, asserted), and `ringref-dos` is ringref without those two keys.
Extension D4c2 (ext-d1-draft-C.md C.15.4, 7.8): DOS-form scripts against Windows-form pairs.  Each case is a
DOS-form host script run with --graphics dos (the N canvas visible; host 640x480, so an N point (x, y) is the
host pixel of present_layout_compute's square integer layout) and a Windows-form host script run with
--graphics windows; both with --checkpoint title-choice=11E0:0735 (the statement after the title MenuZ's
choice is stored in RunIntroAndTitleMenu), after-worldgen=11E0:01B2 and birth-end=11E0:01F7 (the statement
after DestroySequencePlayer and the Birth end's sound).  The pair must give the same coreinput.log (messages and
virtual times), run.log `frame`, `snapshot` and `result` lines, events.log and exit status.  Events released
by I4 (the pending translations, C.13) are written into the Windows-form script as `sync N` lines at the
DOS run's release sync (adapt.log, the harness's log of the DOS filter stage); a translation's events come
from the adapter row (the produced letters and Return), its mouse points from the DOS run's coreinput.log (the
host pixel of the produced virtual-screen point at 640x480 is the point itself).  Cases:
  d-intro-key      X in the DOS pan, the core in its intro            <-> X (the core's skip)
  d-pan-key-title  X in the pan, the core at its ready title          <-> nothing (consumed, I6)
  d-pan-n-title    N in the pan, the core at its ready title          <-> S, Return at once
  d-pan-n-intro    N in the pan, the core in its intro                <-> N, then S, Return at the release
  d-pan-n-early    N at 0.5 s (the core's skip seeks only at movie frame 141: the longest wait, C.13.4)
                   <-> N, then S, Return at the release (each release within the 10 s limit, P22)
  d-box-t4         X at 1 s; Down, Up, Return on the box before the core's MenuZ (T4) <-> X, Return, then S,
                   Return at the release (C.13.6 example 3)
  d-title-arrows   (the DOS intro ended by a consumed X) Down, Down, Return on the box <-> the same
  d-title-space    Space on the box                                   <-> Return
  d-title-hotkey   the box's hotkey e, Return                         <-> P (selects only), Return
  d-title-noquit   q (extension D5P (c): no DOS item, the DOS title has no quit key: consumed), Return
                   <-> Return (Start a New Game; before D5P d-title-quit: the box's added Quit row, the core quit)
  d-title-mouse    a press and release on the box's row 3             <-> a click on control 503, Return at
                   the release (C.13.6 example 5)
  d-birth-key      Return on the box, then X in Birth after the world <-> Return, X (the core's Birth skip)
  d-cancel-frames  N in the pan (core in its intro), the profile chord, X on the Windows profile before the
                   release <-> N, X (the note cancelled the translation: no S, Return; C.15.4 case 12)
Extension D5c (C.15.4 case 9, the DOS setup pages, C.12.7): Return on the title box, X in Birth (the core's skip),
then on the setup pages with the core's setup MenuZ ready (D_SETUP_T on):
  d-setup-escape   Escape on the difficulty page                      <-> C, Return at once (Chieftain: DOS -1
                   is level 0, O5:009B..00A2)
  d-setup-portrait a press and release on the portrait of level 2 (x < 135, O5:0061..0098) <-> P, Return
  d-setup-tribe    Return, Return (difficulty, competition), Escape on the tribe page <-> Return, Return, a click
                   on the core's Custom. (item 0) and Return at the release (D5cR: Custom. has no row; Escape and
                   the release outside the box are its only DOS paths)
  d-setup-nogoback Return (difficulty), a press and release where D5c's Go Back row was on the competition page
                   (D5cR: outside the box, asked again) <-> Return only (no Go Back button click)
  d-setup-bar      Return, Return, then on the tribe page with the core's preselected Custom. Down (the bar's own
                   move, D5cR), Up and Return <-> Return, Return, a click on item 2, Up, Return
  d-switch-custom  started in the Windows profile: Return, Return, a click on the tribe list's Custom. and Return,
                   then the profile chord (D5cR: the DOS name box over the tribe page after the switch) <-> the
                   same without the chord
Extension D5d (C.15.4 case 9, the name pages and dialog 151, C.12.7 I-text and I-wait), from the same start:
  d-text-custom    Return, Return, Escape (the tribe page's Custom. entry, as d-setup-tribe), then on the tribe
                   name page A, b, Ins, Return, and Return on the leader name page <-> the same with Space and Left
                   at the Ins press (O23:0599..05D2) and no Ins
  d-wait-key       Return, Return, Return (D5cR: the tribe page's bar on row 0 while the core preselects Custom.:
                   the first tribe), Return on the leader name page, X on dialog 151 <-> Return, Return, a click on
                   item 1 and Return at the release, Return, X (R:1459:0918: any key)
  d-wait-click     as d-wait-key with a press and release on dialog 151 instead of X <-> a press and release at
                   the point the DOS run gave the core (class X: in dialog 151's window)
Extension D5e (C.15.4 case 10, Customize World, C.12.7 I-custom and the help screen's I-wait): the DOS intro
ended by a consumed X, the title box's hotkey c and Return (Customize World), then on the four questions from
D_CUSTOM_T, each DOS action against a click on dialog 143's Region control at the point the DOS run gave the core:
  d-custom-choices Return (question 1), Down and Return (question 2), a press and release on question 3's item 0,
                   Return (question 4) <-> five Region clicks (0x323 + 4q + i; Down selects only), then Return
                   (the core's OK; its world parameters, then Birth)
  d-custom-nocancel a press and release where ruling 5's Cancel row was below question 1, then Escape (D5eR: both
                   consumed, the question asked again; the core's Cancel is Windows-only) <-> nothing
  d-custom-sync    (D5eR item 2) Return (question 1), Down (question 2), the profile chord, Windows radio clicks on
                   groups 0, 1 and 3, the chord, Up and Return (question 2), Return (question 3), the chord <-> the
                   same clicks and keys without the chords; both runs' presentation-diag.log `custom_sync` has no
                   stale DOS box at any show, the DOS-form run shows both profiles, and each Windows click on a
                   drawn box's group is in the DOS timeline (custom_sel) within 20 ms
  d-custom-help    the right button on question 1, X on the DOS help screen, Return on question 1 <-> a click on
                   the group's help region 0x326, Return (the core's help dialog 135 closes), a Region click
Extension D5f (decision 7; the Hall of Fame's I-wait rows, the Load's host dialog, class W): the DOS intro ended by
a consumed X, then the title box's hotkey and Return:
  d-fame-key       v, Return (View Hall of Fame), X on the DOS Hall of Fame <-> V (selects only), Return, X (the
                   core's WaitForKeyOrClick in ShowHallOfFame ends; the title again)
  d-fame-click     as d-fame-key with a press and release on the Hall of Fame instead of X <-> a press and release
                   at the point the DOS run gave the core (class X: in ShowHallOfFame's dialog 148)
  d-load-cancel    l, Return (Load a Saved Game; the harness's file dialog is cancelled: no --file-answer)
                   <-> L (selects only), Return (the title again)
Extension D5K (the user's D5-6 report of 2026-10-16: no key worked after the Windows-only Go Back), switching with the
profile chord from the setup start above:
  d-goback-keys    Return (difficulty), the chord, the Windows Go Back click (the difficulty page again: MenuZ disables
                   the focused Go Back, 1220:07FC; since extension D5K2 the dialog gives the focus to OK), the chord,
                   DOS Down, Down, Return, the chord, Windows Down, Return <-> the same without the chords (the keys
                   pass; before D5K2 the first Down's form was the clicks D5K's hook gave the core); asserted: the
                   DOS view follows the Go Back, the DOS keys choose difficulty 2, the Windows keys a competition count
  d-goback-mirror  Return, Return (the tribe page), the chord, the Windows Go Back (the competition page; Go Back keeps
                   the focus), the chord, DOS Down, Return, the chord, Windows Down, Return <-> the same without the
                   chords (the keys pass); asserted: the DOS keys choose a count, the Windows keys a tribe
  d-custom-cancel-keys  the title's hotkey c, Return (Customize World), the chord, dialog 143's Windows-only Cancel (the
                   title menu again: its new MenuZ dialog takes the focus), the chord, DOS Down, Down, Return <-> the
                   same without the chords; asserted: Play on EARTH chosen by the DOS keys
  d-custom-cancel-keys asserts besides (extension D5P (a), the user's report of 2026-10-16: the DOS view after a
                   Windows-side return to the title menu): the DOS view's `title_picture` (O2:0BAB: the title
                   picture of the hand-over again) and `title_shape` 1 (square) at the Cancel, and the DOS frames
                   shown after the switch back equal the DOS title frame shown before the choice (presented.log)
Extension D5K2 (the user's direction of 2026-10-16 11:12: a dialog keeps the focus when its focused control is disabled):
  d-goback-winkeys Return (difficulty), the chord, the Windows Go Back click, then Windows Down, Down, Return, Down,
                   Return without a switch back <-> the same without the chord (the Windows-only run of the report);
                   asserted: the Windows keys choose difficulty 2 and a competition count
Extension D5P (the user's report of 2026-10-16 about the DOS frame after a Windows-side return to the title menu, and
the user's direction of 13:56: the 4:3 shape kept on DOS-side returns, no Quit in the DOS title), with presented.log
(--presented 1) and the D5P steps of timeline.log (`title_picture` arg 1 the hand-over's snapshot, 0 composed;
`title_shape` arg 1 square, 0 the 4:3 sub-screen kept behind the box):
  d-custom-cancel-winstart  the user's "already Windows" variant: started in the Windows profile, C (selects only),
                   Return (Customize World), dialog 143's Cancel, the chord, DOS Down, Down, Return <-> the same
                   without the chord; asserted: `title_picture` (composed: the DOS intro ended at the core's choice,
                   C.6.6) and `title_shape` 1 at the Cancel, the DOS frames after the switch d-custom-cancel-keys'
                   DOS title frame (the composed title picture equals the hand-over's), Play on EARTH chosen by
                   the DOS keys
  d-fame-win       v, Return (the DOS Hall of Fame), the chord, X in the Windows graphics (the core's
                   WaitForKeyOrClick ends: a Windows-side return), the chord, DOS Return <-> V, Return, X, Return;
                   asserted: `title_picture` 1 and `title_shape` 1 at the return, the DOS frames after the switch back
                   equal the DOS title frame before the choice, Start a New Game chosen
  d-load-win       l, Return (Load a Saved Game: the DOS slot screen), --slot-input switch (the profile chord on the
                   slot screen: the Windows file dialog, cancelled: no --file-answer), the chord, DOS Return <-> L,
                   Return (the dialog cancelled), Return; asserted as d-fame-win
  d-load-escape    l, Return, --slot-input escape (SL's DOS Escape: a DOS-side return) <-> L, Return; asserted:
                   no `title_picture`, `title_shape` 0 (the box over the slot screen, 4:3), the DOS frames after
                   the return not the title frame (unchanged since SL)
  d-fame-key       (above) asserted besides: no `title_picture`, `title_shape` 0 (the box over the Hall of Fame,
                   4:3), the DOS frames after the return not the title frame (unchanged since D5f)
  d-title-winquit  the chord, Q in the Windows graphics (selects the core's Quit, its sixth item), the chord, DOS
                   Return (no bar on the five DOS rows: consumed), Up (passed: MenuZ to item 4), Return <-> Q, Up,
                   Return; asserted: `title_row` -1 (no bar) after the Windows Q, View Hall of Fame chosen
C.15.4's case 11 (A's chords) is the chords run above; case 13 is D6f's f6-drag below.  Asserted
besides, from the DOS run's adapt.log: the rows that decided its actions, and its pending translations'
counts (starts, releases, cancellations by a user action).
Extension D6f (ext-d1-draft-C.md C.12.8 I-play and I-menubar, C.15.4 case 13; the A canvas in play): S3's host lines to
60,000 ms; the DOS-form run adds the profile chord at 40,000 ms (turn 1, in play: the A frame and the DOS menu bar from
then on, as D6d's runs), the Windows-form run has the same lines without it; both pairs compared as D4c2's (coreinput,
run.log, events.log, exit status), and the DOS run's adapt.log decisions checked.  The D6f actions come at 55,500 ms (no
dialog: S3's Return at 55,000 ms closed the last one; its next line is the Space at 58,000 ms).  A calibration run
(f6-cal: the chord, then (extension D6fS-b: the Help menu is Windows-only in the DOS graphics) the script command
`profile windows`, Alt+H, g (Help > Game Help: the port's message box, W4) and `profile dos` (f6_msgbox), Return, then
Alt+W and two Escapes, at --zoom -1) gives presentation-diag.log's `preskin` places (the bar's titles, the DOS WORLD
drop-down, the message box) and the `pmap` map client:
  f6-fkey   F1, Escape, F7, Escape                  <-> Ctrl+1, Escape, Ctrl+7, Escape (each Ctrl+digit a complete pair
                                                        at the F key's press: commands 401 and 501)
  f6-sound  Alt held, V                             <-> Alt, F, Alt released, o, u (the Sound command 109 through File >
                                                        Options > Sound, the mnemonics of resources.md MENU 128;
                                                        extension D6fS-b: the user's Alt is consumed, so the path's
                                                        first letter has Alt around it)
  f6-menu   a click on the DOS bar's WORLD zone, a click on the DOS drop-down's row 2, Escape <-> the DOS run's posted
            input replayed (f6_replay; extension D6fS-b: the zone's press and release at the World title, the row's
            press at the World popup's corner (on no item), its release at the centre of item 2: I-menubar, command
            503), Escape
  f6-drag   (--zoom -1, C.15.4 case 13) the Game Help message box opened as in f6-cal (two more profile switches) and
            re-skinned on the A canvas, a press on its DOS OK row, a move and the release over the zoomed map layer,
            Return <-> Alt+H, g, Return (the drag posts no click: consumed by the press's decision)
Extension D6fS-b (docs/ext-D6fS-b-record.md; the orchestrator's rulings H2, M2, 3 and 4): the DOS menus in play.  Each
case is S3's lines with the chord and its actions from 55,500 ms; its pair is the DOS run's posted input from then on
replayed in Windows form at the actions' times (f6_replay), compared as above; presentation-diag.log's `preskin`
h2_log1 and h2_log2 give each drop-down level's DOS highlights as presented, in order (row + 1, 0 none, 15 no
drop-down), events.log's `menu` events the commands chosen:
  f6b-keys     Alt+G, Down, Down, Up, Escape: GAME opens with row 0 highlighted (15 1 2 3 2 15), no command, Escape
               ends the menu (Alt down and up)
  f6b-tax      Alt+G, Return: row 0 chosen through its Windows item: command 102, the tax box on the A canvas; Return
  f6b-options  Alt+G, o (the Options row's hotkey), Return (the Options box at level 2 with row 0 highlighted), Down,
               Return: command 106 and the Options box opened again with row 1 highlighted (ruling 4: the drop-downs
               held, no gap), Escape
  f6b-gap      Alt+G, Down six times, Return on GAME's blank row: no command, the menu ends (Alt down and up)
  f6b-hover    (the GAME box's rows from f6b-keys) a click on GAME's zone (x / 60), moves over its rows without the
               button, Escape: the box opened by the mouse, no highlight (15 0 15)
  f6b-drag     a press on GAME's zone, moves with the button held over rows 0 and 1, the release on row 1: the
               highlight follows the pointer (15 0 1 2 15), command 103 (the luxuries box); Return
Extension D7a (C.12.7 I-report; the O14 report renderer, pdos_scn_report.h), S3's lines to 60,000 ms with --presented 1:
  d7a-report-dos   the profile chord at 40,000 ms, Ctrl+1 at 55,500 ms (Advisors > City Status, passed on the A
                   canvas), a press and release at the N point (20, 190) at 57,000 ms in the report's wait <-> the
                   same without the chord, the click where the DOS run gave it (class X: the position is
                   irrelevant); asserted: one I-report/press decision and one produced click, the core outputs
                   equal, timeline.log's `report` (O14:186F, row 67), `report_copy`, `report_end` (exit kind 0)
                   and the return trigger `return` kind 0 (R:0866:25D7) with no fade, the 320x200 N frame shown
                   while the report is open and the A frame after it, presentation-diag's `report` line.
Extension D7b (C.14.2 class P, BRIEF-d7 D7b's 7.8 pair; Intelligence's wait for INFO, pdos_scn_report.h):
  d7b-info-dos     the chord at 40,000 ms, Ctrl+3 at 55,500 ms (Advisors > Intelligence), a press at the N point
                   (300, 52) at 56,700 ms in the INFO wait (DOS: x > 119h, row (y - 1Ch) / 18h = 1), a press at
                   (20, 190) at 57,400 ms in CloseReportScreen's wait <-> the same without the chord, the clicks
                   where the DOS run gave them (the device points); asserted: I-report/info-press then
                   I-report/press, the first click at the dialog's client origin + ceil(16L / 10) of (300, 52)
                   (the second, class X, at the client's centre gives the origin), the core outputs equal,
                   timeline.log's `report` (O14:0D43, row 69) and `report_end` with the exit kind none, and
                   presentation-diag's `report` line (one INFO wait, no nest).
Extension D7c (C.12.7 I-report; the World Map, pdos_scn_world.h), reached as it is reachable now (D6fSb's DOS WORLD
menu comes later):
  d7c-world-dos    the chord at 40,000 ms, F10 at 55,500 ms (I-play/fkey: Ctrl+0 produced, command 504), a press at
                   the N point (20, 190) at 57,000 ms in the map's key wait <-> the same without the chord, Ctrl+0 at
                   55,500 ms, the click where the DOS run gave it (class X); asserted: I-play/fkey then one
                   I-report/press and one produced click, the core outputs equal, timeline.log's `report` (O12:0000,
                   row 76), `report_world` (the DOS map's squares), `report_end` (exit kind 0) and the return trigger
                   kind 0 with no fade, the 320x200 N frame while the map is open and the A frame after it,
                   presentation-diag's `report` line (one map drawn, no copy, nothing unexplained).
Extension D7j (I-palace; the DOS palace, pdos_scn_palace.h), the palace route (an edited copy of build/gamedata's
CAE3540B.SAV with aliveCivsMask 3, as scenarios.py's CONQUEST.SAV, written to build/adapt/PALACE.SAV; seeded and
answered to the Open dialog), 41,000 ms with --presented 1:
  d7j-palace-dos   --graphics dos: the DOS title box's Load (X, l, Return), Space at 27.5..30.5 s (turn 23's units:
                   the palace improvement follows), Return on the KING box at 32.5 s, a press and release at the N
                   point (112, 120) at 34.5 s in the first selection wait (section 3: (x + 12) / 48 + 1, class W),
                   the key 1 at 36.5 s (style 0), a press at the N point (20, 190) at 39.5 s in the last wait (after
                   the reveal; class X) <-> --graphics windows: the Load as the Windows title's L and Return, the same
                   keys, clicks where the DOS run gave them; asserted: the decisions I-palace/press, I-palace/key and
                   I-palace/wait-press, two produced clicks, the core outputs equal, timeline.log's `palace` (O17:0000,
                   row 124), `palace_choice` 3, `palace_style` 0, the reveal (sequence 4, frame 0 at the style's
                   instant, `palace_reveal_end` 146 frames later), `palace_end` (exit kind 1, O17:07DC) and the
                   return's fade from black (R:0238:1B44, 30 frames), the 320x200 N frame from the palace's start to
                   its end and the A frame after it, presentation-diag's `palace` line.
Extension D7d (C.12.7 I-city; the DOS city screen, pdos_scn_city.h), S3's lines to 56,500 ms with --presented 1 (S3
founds Rome at 42,000 ms; its city screen runs from 52,183 ms to S3's Return at 55,000 ms):
  d7d-city-dos     the chord at 40,000 ms, then on the DOS city screen a press at the N point (136, 32) (a corner
                   square of the 5x5 map, outside the radius: DOS redisplays, the core's '#'; R:0D12:5A60) at
                   52,700 ms, h at 53,300 ms, a press at (184, 64) (the map square east of the city) at 53,900 ms
                   and at (104, 110) (the INFO tab, R:0D12:4BBA) at 54,500 ms, S3's Return at 55,000 ms <-> the
                   same without the chord, '#', h and i as their character messages and the click where the DOS
                   run gave them; asserted: I-city/press, I-city/key, I-city/press twice, I-city/key (Return,
                   passed with its own release: both city screens leave on it), one produced click, the core outputs
                   equal, timeline.log's `city` (R:0D12:0045) and `city_end` (R:0D12:5CC2), the 320x200 N frame
                   shown while the screen is open, presentation-diag's `city` line (one session, every self-check
                   equal to the core's totals).
Extension D7e (C.12.7 I-wait; the DOS city view, founding scene and animations, pdos_scn_cityview.h), S3's lines with
the chord at 40,000 ms and --presented 1 (S3's Return at 48,000 ms leads to Rome's founding scene from 48,002 ms;
extension D7g2: that Return closes the instant advice note first, I-wait/note-return, the first row of each pair):
  d7e-found        to 53,000 ms: S3's Return at 52,000 ms in the founding scene (I-wait/key) <-> the same without the
                   chord; asserted: the row, the core outputs equal, timeline.log's `found` (O22:0EAF), `found_fade`
                   (O22:10FC), `found_end` (no view: exit kind 2, O22:113E) with the city screen at the same instant and
                   no return between, the N frame from the founding on, presentation-diag's `cityview` line.
  d7e-view         to 61,000 ms, S3's lines before 52,000 ms and a Return at 60,000 ms: the founding's 40 steps, its
                   fade, the city view -3 drawn 60 frames later with the HILL.PAL fade-in and the cycling 90 frames
                   after it, the Return (I-wait/key) ending the view (exit kind 2, O19:0FCF), the founding's end and the
                   city screen <-> the same without the chord; asserted as d7e-found, with the fades' frames.
  d7e-city         to 56,000 ms: on the city screen v at 53,000 ms (I-city/key), a Return at 54,000 ms in the view
                   (I-wait/key), S3's Return at 55,000 ms (I-city/key) <-> the same without the chord, v as its
                   character message; asserted: the rows, the core outputs equal, the view -1 drawn and cycling at once,
                   its end, the city screen drawn again, the city's end with the exit kind 1B44 (R:0D12:4FE3's VIEW)
                   and its return, the N frame throughout, the `cityview` line (back_to_city 1, the citizens
                   drawn).
Extension D7l (I-space; the DOS spaceship screen, pdos_scn_space.h), the spaceship route (an edited copy of
build/gamedata's CAE3540B.SAV with spaceshipFlags |= 200h, as scenarios.py's SHIP.SAV, written to build/adapt/SHIP.SAV;
seeded and answered to the Open dialog), 38,000 ms with --presented 1:
  d7l-space-dos    --graphics dos: the DOS title box's Load (X, l, Return), World > Spaceships (Alt+W, s) at 28 s,
                   Return on "Which nation?" at 31 s, Space at 34 s on the spaceship screen (DOS: any key ends it;
                   I-space/end: a click in the spaceship window) <-> --graphics windows: the Load as the Windows title's
                   L and Return, the same keys, the click where the DOS run gave it (move, press and release at the
                   Space's instant, as the DOS form's produced click); asserted: the decision I-space/end, one produced
                   click, the core outputs equal, timeline.log's `space` (O18:0000, row 78) and `space_end` (exit kind
                   1, O18:016D), the return's fade from black (R:0238:1B44, 30 frames), the 320x200 N frame from the
                   screen's open to its end and the A frame after it, presentation-diag's `space` line.
                   Extension D6fS-b: in the DOS form Alt+W opens the DOS WORLD box and s only highlights its
                   SpaceShips row (R:1D05:03FD), so Return at 29 s chooses it (I-menubar/choose: a click on the World
                   popup's item 506); the Windows form replays the DOS run's posted menu input (f6_replay); asserted:
                   two produced clicks, the second in the spaceship window.
Extension D7m (C.12.7 I-report, C.12.5 I-menu; the end of the game, pdos_scn_end.h), the conquest route (D7j's save
edit, written to build/adapt/ENDGAME.SAV; REPLAY.REP answered to the replay's Save dialog), 82,500 ms with
--presented 1, both runs --graphics windows:
  d7m-end-dos      the Windows title's L and Return, Space for turn 23's units, the palace improvement by keys
                   (Return, 1, 1, Space), Space on the newspaper and the conqueror ending, the profile chord at
                   45 s (the power graph's wait), Space (46.5 s), q and Return (48.5 s: Quick Replay), Space in
                   its wait (52.5 s), w and Return (54.5 s: Write Replay to Disk), n and Return (57.5 s: No
                   replay, the item the bar opens on: n is consumed, the DOS box searches below the bar),
                   Space every 3 s from 60.5 s (the score, the rating, the Hall of Fame) <-> the same without
                   the chord, the letters the DOS form produced (Q, W) at the same times; asserted: the
                   decisions (I-report/key, I-menu/hotkey and I-menu/return-escape twice, I-menu/key), the core
                   outputs equal, the same REPLAY.REP, timeline.log's `report` rows 122, 103 (twice), 75 and 120,
                   `report_graph`, `report_replay` (twice), `report_defer` (mode 3: the view from PlayReplay),
                   `report_rating`, five `report_end` (two O9:0877), the 320x200 N frame in each view after the
                   chord, and presentation-diag's `report` line (one graph, one rating, two replay maps, the
                   question's words equal to DOS's three times, the Hall of Fame's play palette).
Extension D6fSc (docs/ext-D6fSc-record.md; the user's report of 2026-10-17 about 18:28 UTC): the named boxes' DOS
texts in play, S3's lines to 60,000 ms with the profile chord at 40,000 ms; presentation-diag.log's `preskin` abox_*
give the last A box's pairing (abox_pair: 1 the quit question's DOS text, 2 the revolution question's, 3 the tax
menu's, 4 the luxuries menu's), header lines (abox_first), rows and DOS width (abox_right - abox_x: the widest line
+ 8, R:1D05:059D):
  f6c-quit-cal     Ctrl+Q at 55,500 ms, Escape at 56,500 ms: pairing 1, DOS's two header lines, two rows, 103
  f6c-retire-cal   File > Retire (in the Windows graphics, f6_open), Escape: the same
  f6c-rev-cal      Ctrl+R, Escape: pairing 2, one header line (DOS's 216 pixels kept whole), two rows, 224
  f6c-tax-cal      Ctrl+T, Escape: pairing 3, one header line
  f6c-lux-cal      Ctrl+L, Escape: pairing 4, one header line
  f6c-quit         Ctrl+Q, a press and release on the DOS row 0 (Keep Playing, below DOS's two header lines; its point
                   from f6c-quit-cal's places) <-> Ctrl+Q, a click on the core's item control at the release (where
                   the DOS run gave it) and Return at the release sync (I-menu/release): the game goes on
  f6c-rev          Ctrl+R, a press and release on the DOS row 0 (No thanks.) <-> the same form: no revolution
  asserted besides: the click cases' decisions I-menu/press and I-menu/release and their pairing.
Extension D7k (I-menu; the DOS leader screen, pdos_scn_leader.h): the audience of the loaded CAE3540B.SAV
(load-save.script's, 2.5 s later: turn 23's units moved, the Zulu emissary's question, Shaka's audience at 33.5 s):
  d7k-leader-cal   --graphics dos: the DOS title box's Load (X, l, Return), Space for the units, Return for the
                   emissary (Yes) and the greeting, the treaty offer's choice by its letter a (Accept) and Return
                   (35.5 s), Return on the later speeches: the leader line's box place (the leader message at DOS's
                   (36, 139), 8-pixel lines) and I-menu/hotkey;
  d7k-leader-dos   the same with the choice by a press and release on the DOS row 1, Accept (its N point from the
                   calibration) <-> the Windows title's L and Return, the same keys, a click where the DOS run gave the
                   core at the release and Return at the release sync; asserted: I-menu/press and I-menu/release, one
                   produced click, the core outputs equal, timeline.log's `leader` (O6:1D2B) and `leader_end` (O6:16B9,
                   exit kind 1) and the return's fade from black (R:0238:1B44, 30 frames), the 320x200 N frame from the
                   screen's start to its end and the A frame after the return, presentation-diag's `leader` line and
                   the replay's `leader` count (nothing replayed on the leader screen's shadows).
Extension D7f (C.12.8 I-menu list rows, I-text; the DOS list, entry, production, buy and stack boxes, pdos_rdlg.h): S3's
lines with --presented 1 and the chord at 40,000 ms in the DOS forms (Rome's city screen from 52,183 ms), and the
loaded save of d7j for the stack, each DOS form against its Windows form:
  d7f-prod         c on the city screen at 52,700 ms (the production list, dialog 140), S3's Return at 55,000 ms on the
                   DOS menu (the bar on row 0) <-> hchar c, the click where the DOS run gave the core (item 0) and
                   Return at the last release's sync; asserted: I-city/key, I-menu/list-key, the pick's 5 releases
                   (LB_DONE, Return at LB_SEL), one produced click, the core outputs equal, presentation-diag's `rdlg`
                   line (one key, five pick steps, no -1), the 320x200 N frame while the menu is open.
  d7f-buy          b (the buy question, R:0D12:4CDF), S3's Return on " Yes" <-> hchar b, the click on the core's
                   MenuZ item and Return at the release; asserted as d7f-prod (one release).
  d7f-name         r (the rename prompt, dialog 137), A and b at 53.5 and 54 s, S3's Return <-> hchar r and the same
                   keys; asserted: I-city/key, I-text twice and I-text/edit/core-ready (passed), the core outputs
                   equal, the `rdlg` line, the N frame.
  d7f-find         S3's lines to 52,700 ms, Escape (53 s; the city screen ends), / (54 s: Find City, dialog 131), Down
                   (55 s; one city: the bar stays, consumed), Return (56 s) <-> the same without Down and Return at
                   the last release's sync (Rome is already the list's selection: the pick needs no event); asserted:
                   I-city/key, I-play/key, I-menu/list-key twice, the pick's 5 releases, no produced click, the core
                   outputs equal, the `rdlg` line, the 640x480 A frame.
  d7f-stack        --graphics dos: the DOS title box's Load (X, l, Return) of STACK.SAV (d7j's edit), a click on map
                   square (66, 11) at 28 s (the Legion and the Cavalry: dialog 141, MoveCivUnits 11F0:0BFA), a click
                   on the DOS popup's row 0 at 29 s, Return at 31 s <-> --graphics windows: the Load as the Windows
                   title's L and Return, the same square, the click where the DOS run gave the core (the core's row 0)
                   and Return at the same instants; asserted: I-play/press, I-menu/list-press, I-menu/list-key, two
                   clicks, the core outputs equal, the `rdlg` line (one press, one key, one wake), the A frame.
Extension D6fSd (docs/ext-D6fSd-record.md; the brief verify/BRIEF-d6fsd.md): the KING.TXT sections by name and the DOS
places.  presentation-diag.log's `preskin2` line gives the last A box's section (abox_src: the 31-bit FNV-1a hash of
its name, 0 none), DOS place (abox_dos 1, abox_dx, abox_dy: its ShowTextDialog call's x, y, the quit question's
(100, 80)), the map window's client origin (abox_mcx, abox_mcy) and the canvas (abox_cw, abox_ch), and the last MenuZ
box's on either canvas (mz_id, mz_pair, mz_src); the A box then stands at origin + 2 x (dx - 80, dy - 8), clamped
inside the canvas (abox_ax, abox_ay).  Extension D7g2 (the user's direction of 2026-10-18 10:57): the A box's centre at
its Windows window's centre (abox_win_l..b), clamped; the DOS place stays in the diagnostics:
  f6c-rev-cal      now pairing 5 (the section REV by its name: the same text), abox_src REV's hash, DOS (64, 80)
  f6c-quit-cal, f6c-retire-cal, f6c-tax-cal, f6c-lux-cal   no section, DOS (100, 80)
  f6d-tax          Ctrl+T, a press and release on the DOS row 0 of the tax box at its DOS place <-> the same form (the
                   tax rate the row's)
  d7j-palace       (D7j's pair; its KING box closed by Return, on the N canvas at D7j's (20, 16)): mz_pair 5, mz_src
                   PALACE's hash
  d7k-leader-cal, d7k-leader-dos   (D7k's audience; the leader messages paired in the leader font): preskin2's
                   mz_sect, mz_s0.. (the MenuZ calls ended with a box of a section paired by its name, in order: PEACE,
                   TREATY), mz_fall, mz_f0.. (unpaired: THREAT, D7k's text), mz_miss 0 (every byte drawn in the font)
Extension D7n (C.12.7 I-report; the conqueror ending and its leaders, pdos_scn_end.h; the nuclear explosion,
pdos_aplay.h), two edited saves written to build/adapt (test input only):
  d7n-conq-dos     CONQUEST.SAV (D7m's edit, and the replay log's two 0Dh events with the human as the destroyer,
                   the second's victim 3), --graphics windows, D7m's keys to the palace's end and the map's Space at
                   41.5 s (the conqueror ending), the profile chord at 39.5 s, Space at 60 s (the ending's wait) <->
                   the same without the chord; asserted: I-report/key, the core outputs equal, timeline.log's
                   `report` row 114 (O9:0DDE), two `conq_leader` (O9:0F79) with the fade to black (O9:1079, 30
                   frames), `conq_head`, the fade-in (O9:124C, 48 frames), `conq_trophy` (places 0 and 6),
                   `conq_text`, `conq_dissolve` and `conq_shown` (G#10(1, 1Eh): 219 frames), `conq_final` (2
                   trophies), `report_end` (exit kind 1) and the return R:0238:1B44, the 320x200 N frame while the
                   ending shows, presentation-diag's `report` conq_* counters and no row 114 counter in `pdos_rows`.
  d7n-nuke-dos     NUKE.SAV (the human's unit 0 made a Nuclear at (61, 12), beside the city at (60, 12)),
                   --graphics dos: the DOS title box's Load, the keypad's 4 at 27.5 s (the nuclear attack:
                   AnimateNuclearExplosion), Return at 44 s (the message after it) <-> --graphics windows: the
                   Windows title's L and Return, the same keys; asserted: the core outputs equal, presentation-diag's
                   `aplay` line (one explosion, its frames, NUKE1's palette once, one return), timeline.log's return
                   R:0238:1BEB (exit kind 2) and its 30-frame fade, no row 110 counter in `pdos_rows`, the A frame.
Extension D7g (I-menu/advice; the orchestrator's ruling of 2026-10-17 15:46): an edited CAE3540B.SAV (CHIEF.SAV: civ 2
out of aliveCivsMask, so turn 23 ends without an audience; civResearchProgress[1] 4000h, so turn 24's first city pass
completes the research; difficultyLevel 0 and gameOptions bit 0, CompleteResearch's condition for the recommendation):
the Load, Space for turn 23's four units (28..31 s), Space and Space on the discovery (32, 33 s), Return on its page
(34 s): the recommendation (dialog 136) and the research choice (dialog 145) follow; Return at 40 s chooses.
  d7g-dos          --graphics dos: no key for the recommendation (the presentation's dismissal, Return at the sync its
                   MenuZ waits) <-> d7g-dos-win: --graphics windows, the Windows title's L and Return, the same keys
                   and Return (press and release) at the instant the DOS run's dismissal was posted; asserted: the rows,
                   presentation-diag's adv_shown 1, adv_posted 1, adv_held 1, adv_ended 1 and abox_pair 16 (the
                   research choice paired) in the DOS run, adv_posted 0 and adv_held 0 in the Windows run (no
                   dismissal with the Windows graphics), one posted dismissal, the core outputs equal.
  d7g-flip         d7g-dos with the profile chord at 36 and 38 s (to the Windows graphics and back during the research
                   choice: the held picture kept) <-> d7g-dos-win; asserted: the same counts, the core outputs equal.
  d7g-switch       --graphics windows with the chord at 36 s while the recommendation waits: the dismissal posted at
                   the switch <-> d7g-switch-win: the same lines without the chord and Return at that instant; asserted:
                   adv_posted 1 after 36 s, adv_held 1, adv_ended 1, the core outputs equal.
  d7g-esc          d7g-dos with Escape at 40 s: I-menu/escape-row, a click on the core's item 0 (the first advance) and
                   Return at the release sync <-> d7g-esc-win: the Windows form's dismissal, the click where the DOS
                   run gave the core and Return at that sync; d7g-esc-ret: DOS form, only Return at that sync (the
                   opening row by the core's own key); asserted: the row, one click, the core outputs equal, and the
                   game's memory at the end equal to d7g-esc-ret's in every global but the input's own record.
  asserted besides: d7f-buy's DOS run (the buy question, another dialog-136 box): adv_shown 0, adv_posted 0.
  extension D7g2: in d7g-dos, d7g-flip, d7g-switch and d7g-esc the research choice centred on its Windows window
                   (clamped) and the held recommendation (preskin2's held_ax, held_ay, held_w, held_h) beside it, both
                   whole on the canvas; extension D7g3: the held recommendation's left and bottom sides on the Status
                   window's (preskin2's st_l, st_t, st_r, st_b), its width the Status window's (even: 2x).
Extension D7h (C.12.7 I-pedia; the DOS Civilopedia, pdos_scn_pedia.h), the loaded CAE3540B.SAV (D_LOAD, as d7l's):
  d7h-pedia        --graphics dos: Alt+C (the DOS CIVILOPEDIA box), m (its Military Units row), Return (I-menubar/
                   choose: command 604, ShowCivilopediaSection(3)); a press on the DOS units index's first entry at
                   the N point (20, 18) (I-pedia/index-press: the core's list item of the same unit, decision 10's
                   pairing, made the list box's selection, then Return at LB_SEL); Space on the entry's page A and
                   again on its page B (I-pedia/page-key: Return, RunPediaModalLoop's two waits) <-> --graphics
                   windows: the DOS run's posted menu input replayed (f6_replay), the click it gave the list box at
                   the press's instant (none when the item is already the list's selection), Return at the pick's
                   last release sync and at the pages' keys; asserted: the I-pedia rows, the pair's core outputs
                   equal, presentation-diag's `pedia` line (two indexes, one pick, one entry with pages A and B), the
                   timeline's pedia_index (arg 2), pedia_pick and pedia_page steps, the 320x200 N frame from the index
                   to the end.
Extension D7i (I-wait, I-menu; the discovery, the newspaper, New Cabinet and the quiz, pdos_scn_news.h): edited copies of
CAE3540B.SAV (civ 2 out of aliveCivsMask, Chieftain), each in DOS form against its Windows form (the Windows title's L and
Return, the same keys; a press where the DOS run gave the core); asserted: the rows after turn 23's four units (Space at
28..31 s), the core outputs equal, the same DOS scenes behind the Windows graphics (presentation-diag's `news` counts
equal: kept for a switch), timeline.log's steps, the shows and the `news` line in the DOS-form runs.
  d7i-disc         civResearchProgress[1] 4000h (turn 24's research: dialog 146): a left press at 36 s (I-wait/press);
                   asserted: news rows 23 and 24 at the opening, the 30-step fade from it, disc_faded 180 frames later,
                   news_end after the press, the 320x200 N frame, discs 1, disc_fades 1, cells 1, dos_texts 1.
  d7i-disc-early   the same with Space at 32 s, during the fade (I-wait/key): the discovery ends, no disc_faded.
  d7i-news         the same with g_gameOptions bit 3 cleared (ShowNewspaper(-1)): Space at 34 s (I-pass/key on the A
                   frame); asserted: news row 101 and news_shown 1 on the A canvas, the A frame, news_a 1, dos_texts
                   2 (the headline DOS's sentence, the slogan KING.TXT's section).
  d7i-cab          byte 714h 0 (Anarchy ends at turn 24): Return at 33 s on the government menu (I-menu/return-escape),
                   Space at 36 s (I-wait/key); asserted: news row 119 (O5:1BA2), the N frame, cabinets 1.
  d7i-quiz         gameTurn 49 (turn 50's quiz): Return at 33 s on the answers (the re-skinned box, I-menu/return-
                   escape), Space at 35 s on the result (I-wait/key); asserted: news row 26 (O16:002C), news_end with
                   the exit kind 1 and the return R:0238:1B44, the N frame, quizzes 1, quiz_texts 2, cells 1.
Extension D7g2 (I-wait/note-*, I-menu; the notes, the government menu, the sale question; pdos_rdlg.h, pdos_reskin.h):
edited copies of CAE3540B.SAV (NOTE.SAV: civ 2 out; GOV.SAV: also Anarchy ending at turn 24), each DOS run against its
Windows form; asserted: the rows after turn 23's first unit, the core outputs equal:
  d7g2-note-ret, d7g2-note-key, d7g2-note-press   'i' at 28 s on a Militia (the error note, dialog 135), closed at 29 s
                   by Return (I-wait/note-return), X (I-wait/note-key) or a left press (I-wait/note-press) <-> Return
                   at 29 s or at the posted Return's sync; asserted: rdlg notes 1, note_paired 1, one posted Return
                   (none for Return), the note's A element (rdlg's note_ax..note_cy) centred on its Windows window.
  d7g2-gov-cal, d7g2-gov-dos   Space for the four units: the government menu (dialog 136; DOS (100, 64)) centred on
                   its Windows window; a click on its DOS row 1 (I-menu/press, I-menu/release) <-> d7g2-gov-win.
  d7g2-sale-dos    S3 with the chord at 40 s, a press on the DOS city screen's first improvement row at 53 s: the sale
                   question (pairing 18) at DOS's (128, 80) on N (preskin2's nbox_*); S3's Return chooses No. <->
                   d7g2-sale-win.
Extension D7o (BRIEF-d7.md decision 13): --representative (test.cmd checked) runs one D7 pair per scene family, a
unit's first unless named: d7e-found for the city view, the founding and the animations (not d7e-view, d7e-city),
d7f-buy for the R lists and boxes (not the other four; D7g's runs read its DOS run), d7n-conq for the conqueror ending
and the explosion (not d7n-nuke); D7g's pairs run in parallel as one entry (their checks read each other's runs);
D7i's five pairs (the discovery, its early end, the newspaper, New Cabinet, the quiz: four scene families
whose checks share one run set) run as one entry; D7h2's two pairs and D7g2's runs (the notes, the government menu,
the sale question) likewise; every other D7 unit has one pair.  Without it every entry runs (D7o's full runs, the gate record).
Prints PASS/FAIL lines and EXT_ADAPT_OK or EXT_ADAPT_FAILED=n.  Only claude/port/build is written.
"""
import concurrent.futures
import pathlib
import shutil
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
sys.path.insert(0, str(HERE))
import gate3b      # noqa: E402
import saveedit    # noqa: E402  (extension D7j: the palace route's save)

DOSDATA = BUILD / "dosdata"
WORK = BUILD / "adapt"
D7_REPRESENTATIVE = False            # extension D7o (decision 13): --representative, one D7 pair per scene family
PROFILE = ["hkey down 11 1D ctrl", "hkey down 10 2A ctrl shift", "hkey down 08 0E ctrl shift ch 7F",
           "hkey down 08 0E ctrl shift repeat ch 7F", "hkey up 08 0E", "hkey up 10 2A",
           "hkey up 11 1D"]
FULL = ["hkey down 12 38 alt", "hkey down 0D 1C alt ch 0D", "hkey up 0D 1C", "hkey up 12 38"]
CHORDS = [(5000, PROFILE), (10000, FULL), (15000, PROFILE), (23000, PROFILE), (23900, PROFILE),
          (32310, PROFILE), (50000, FULL), (59000, PROFILE)]
CHECKPOINTS = ["after-worldgen", "after-setup", "turn", "space"] + \
              ["turn-%d" % k for k in range(2, 6)] + ["space-%d" % k for k in range(2, 5)]


def s3_row():
    for runid, script, ms, extra in gate3b.SCENARIOS:
        if runid == "gate3b-s3":
            return HERE / script, ms, list(extra)
    raise SystemExit("ext_adapt.py: gate3b has no S3 row")


def host_form(script):
    """new-game.script's input lines in host form: [(ms, form)]"""
    out = []
    for raw in script.read_text(encoding="utf-8").splitlines():
        w = raw.split()
        if not w or w[0].startswith("#") or w[0] == "hwnd":
            continue
        if w[0] != "at" or len(w) < 4:
            raise SystemExit("ext_adapt.py: unexpected line %r" % raw)
        t = int(w[1])
        if w[2] == "keydown" and len(w) == 6:
            out.append((t, "hkey down %s %s ch %s" % (w[3], w[4], w[5])))
        elif w[2] == "keyup" and len(w) == 5:
            out.append((t, "hkey up %s %s" % (w[3], w[4])))
        elif w[2] == "char" and len(w) == 4:
            out.append((t, "hchar %s" % w[3]))
        else:
            raise SystemExit("ext_adapt.py: no host form for %r" % raw)
    return out


def write_input(path, lines, chords):
    """the host-input file: the converted lines and the chords, in time order (a chord's lines 10 ms
    apart; equal times keep the script's line first); returns the file line numbers of the chord
    lines"""
    rows = [(t, 0, i, form) for i, (t, form) in enumerate(lines)]
    for k, (t, chord) in enumerate(chords):
        rows += [(t + 10 * i, 1, k * 100 + i, form) for i, form in enumerate(chord)]
    rows.sort()
    text = ["# ext_adapt.py: S3 in host form%s (draft A 12.4)" % (" with chords" if chords else "")]
    text += ["at %d %s" % (t, form) for t, _o, _i, form in rows]
    path.write_text("\n".join(text) + "\n", encoding="utf-8")
    return {2 + k for k, row in enumerate(rows) if row[1] == 1}


def host_rows(out):
    """hostinput.log: [(file line, form, events, cmd)] ("host virtual_us US sync N line L FORM events
    E cmd C")"""
    path = out / "hostinput.log"
    rows = []
    if path.is_file():
        for l in path.read_text(encoding="utf-8").splitlines():
            w = l.split()
            if len(w) == 12 and w[5] == "line" and w[8] == "events" and w[10] == "cmd":
                rows.append((int(w[6]), w[7], int(w[9]), w[11]))
    return rows


def execute(variant, name, host_input, ms, extra):
    run = BUILD / "run" / ("adapt-" + name)
    out = BUILD / "harness" / variant / "adapt" / name
    for d in (run, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    args = [str(hostbin.program(BUILD, variant, "civ_harness")), "--gamedata", str(BUILD / "gamedata"),
            "--run", str(run), "--out", str(out), "--datetime", "1992-01-01 12:00:00",
            "--core", "game", "--max-steps", "900000000", "--max-virtual-ms", str(ms),
            "--oob-allowlist", str(BUILD / "cache" / "oob-allowlist.txt"),
            "--dos-data", str(DOSDATA), "--core-input-log", "1", "--host-input", str(host_input)]
    args += extra
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return out, p.returncode


def trace(out):
    """the compared lines, or None"""
    files = [out / n for n in ("run.log", "events.log", "coreinput.log")]
    if not all(f.is_file() for f in files):
        return None
    run_log = files[0].read_text(encoding="utf-8", errors="replace").splitlines()
    return {"coreinput": files[2].read_text(encoding="utf-8", errors="replace").splitlines(),
            "frames": [l for l in run_log if l.startswith("frame ")],
            "state": [l for l in run_log if l.startswith("snapshot ") or l.startswith("result ")],
            "events": files[1].read_text(encoding="utf-8", errors="replace").splitlines()}


def first_difference(a, b):
    for what in ("coreinput", "frames", "state", "events"):
        x, y = a[what], b[what]
        for i in range(max(len(x), len(y))):
            u = x[i] if i < len(x) else "(none)"
            v = y[i] if i < len(y) else "(none)"
            if u != v:
                return "%s line %d: %s | %s" % (what, i + 1, v[:140], u[:140])
    return None


def end_counts(out):
    path = out / "profiles.log"
    if not path.is_file():
        return {}
    end = next((l.split() for l in path.read_text(encoding="utf-8").splitlines()
                if l.startswith("end ")), [])
    try:
        return {end[i]: int(end[i + 1]) for i in range(1, len(end) - 1, 2)}
    except (ValueError, IndexError):
        return {}


# ---- extension M (ext-d1-draft-D.md 16.5) ------------------------------------------------------------
M_HOST = ["--host-size", "1920x1440", "--presented", "1"]
M_K = 3                                     # 1920x1440: the 640x480 game screen at k = 3, offset 0
ZOOM_VKS = {"BB": "zoom_in", "6B": "zoom_in", "BD": "zoom_out", "6D": "zoom_out", "30": "zoom_reset",
            "60": "zoom_reset"}
# extension UX4b (begin; the user's choice of 2026-10-16 about 15:05 UTC: "Add Ctrl+Shift+Home"): VK_HOME, the gray
# key (scan 147) and the keypad's 7 with Num Lock off (47), is the zoom reset too
ZOOM_VKS["24"] = "zoom_reset"
# extension UX4b (end)
# the small-map branch of PollMouseClick (1108:010B, then CenterMapOnSmMapClick 1210:056E and
# FlushInputEvents 11F0:4EA0 at 1108:0139) and CenterMapOnSmMapClick's body: events.log `mark` lines
SM_MARKS = ["--mark", "smclick=1108:010B", "--mark", "smcentre=1210:057C"]
MAP_PT = (960, 700)                         # host: virtual (320, 233), inside the map window in play
OFF_PT = (5, 5)                             # host: virtual (1, 1), not the map


def zoom_chord(vk, scan, repeat=False):
    lines = ["hkey down 11 1D ctrl", "hkey down 10 2A ctrl shift", "hkey down %s %s ctrl shift" % (vk, scan)]
    if repeat:
        lines.append("hkey down %s %s ctrl shift repeat" % (vk, scan))
    return lines + ["hkey up %s %s" % (vk, scan), "hkey up 10 2A", "hkey up 11 1D"]


ZOOM_EVENTS = [(6000, zoom_chord("BB", "0D", True)), (16000, zoom_chord("6D", "4A")),
               (24500, zoom_chord("30", "0B")), (50500, zoom_chord("6B", "4E", True)),
               (56000, ["hwheel 120 %d %d" % MAP_PT]), (56300, ["hwheel -240 %d %d" % MAP_PT]),
               (56600, ["hwheel 120 %d %d" % OFF_PT]), (56900, zoom_chord("BD", "0C")),
               (57200, zoom_chord("60", "52")), (59300, zoom_chord("BB", "0D")),
               (66000, zoom_chord("30", "0B", True))]
# extension UX4b (begin): Ctrl+Shift+Home in play, between the S3 lines (59,350 .. 61,000 and 61,050 .. 64,000 ms
# are free), each from level 1 (the zoom in at 59,300 ms) and followed by a zoom in back to level 1 300 ms later, so
# the run stays at level 1 until the reset at 66,000 ms as before: the gray Home (level 1 to 0), then the keypad's
# Home with an auto-repeat
ZOOM_EVENTS += [(59600, zoom_chord("24", "147")), (59900, zoom_chord("BB", "0D")),
                (62000, zoom_chord("24", "47", True)), (62300, zoom_chord("6B", "4E"))]
# extension UX4b (end)
PLAIN_KEYS = [(69000, "hkey down BB 0D ch 3D"), (69050, "hkey up BB 0D"), (69300, "hkey down BD 0C ch 2D"),
              (69350, "hkey up BD 0C"), (69600, "hkey down 30 0B ch 30"), (69650, "hkey up 30 0B")]


def expected_cmd(form):
    w = form.split()
    if w[0] == "hkey" and w[1] == "down" and "ctrl" in w and "shift" in w and w[2] in ZOOM_VKS:
        return "none" if "repeat" in w else ZOOM_VKS[w[2]]
    if w[0] == "hwheel":
        if (int(w[2]), int(w[3])) == OFF_PT:
            return "none"
        return "zoom_in" if int(w[1]) > 0 else "zoom_out"
    return "none"


def write_rows(path, rows, title):
    """the host-input file from [(ms, order, text)] in time order (equal times keep `order`); returns
    {file line: text}"""
    rows = sorted(rows)
    text = ["# ext_adapt.py: %s (draft D 16.5)" % title] + ["at %d %s" % (t, f) for t, _o, f in rows]
    path.write_text("\n".join(text) + "\n", encoding="utf-8")
    return {2 + k: row[2] for k, row in enumerate(rows)}


def pmap_line(out):
    """presentation-diag.log's map-layer line as {name: [values]}"""
    path = out / "presentation-diag.log"
    if not path.is_file():
        return {}
    line = next((l for l in path.read_text(encoding="utf-8").splitlines() if l.startswith("pmap ")), "")
    d = {}
    key = None
    for w in line.split()[1:]:
        try:
            v = int(w)
        except ValueError:
            key = w
            d[key] = []
            continue
        if key is not None:
            d[key].append(v)
    return d


def mouse_posts(trace_):
    """coreinput.log's mouse posts: [(msg, x, y, virtual_us)]"""
    out = []
    for l in trace_["coreinput"]:
        w = l.split()
        if len(w) >= 13 and w[4] in ("0200", "0201", "0202", "0204", "0205"):
            out.append((w[4], int(w[10]), int(w[12]), int(w[2])))
    return out


def m_runs(variant, lines, ms, extra, plain_trace, report):
    """extension M's three 7.8 runs and their checks"""
    script_rows = [(t, 0, form) for t, form in lines]
    # zoomkeys: the chords and the wheel
    rows = list(script_rows)
    for k, (t, forms) in enumerate(ZOOM_EVENTS):
        rows += [(t + 10 * i, 1 + k * 100 + i, f) for i, f in enumerate(forms)]
    zk_in = WORK / "s3-host-zoomkeys.hostinput"
    zk_lines = write_rows(zk_in, rows, "S3 in host form with the zoom chords and the wheel")
    zk, rc_zk = execute(variant, "zoomkeys", zk_in, ms, extra + M_HOST)
    z = trace(zk)
    report(z is not None and plain_trace is not None, "zoomkeys: run.log, events.log and coreinput.log "
           "written (exit %d)" % rc_zk)
    if z is not None and plain_trace is not None:
        diff = first_difference(plain_trace, z)
        report(diff is None, "zoomkeys equals the plain run (coreinput %d, frames %d, snapshot/result %d, "
               "events %d)%s" % (len(z["coreinput"]), len(z["frames"]), len(z["state"]), len(z["events"]),
                                  "" if diff is None else ": first difference " + diff))
    hr = host_rows(zk)
    zoom_lines = {n for n, f in zk_lines.items() if any(f == g for _t, forms in ZOOM_EVENTS for g in forms)}
    got = [(n, zk_lines[n], ev, cmd) for n, _f, ev, cmd in hr if n in zoom_lines]
    bad = [g for g in got if g[2] != 0 or g[3] != expected_cmd(g[1])]
    report(len(got) == len(zoom_lines) and not bad,
           "zoomkeys: %d chord and wheel lines, each `events 0` with its command (zoom_in %d, zoom_out "
           "%d, zoom_reset %d, none %d)%s" % (
               len(got), sum(1 for g in got if g[3] == "zoom_in"), sum(1 for g in got if g[3] == "zoom_out"),
               sum(1 for g in got if g[3] == "zoom_reset"), sum(1 for g in got if g[3] == "none"),
               "" if not bad else ": line %d %r events %d cmd %s" % bad[0]))
    shows = 0
    pres = zk / "presented.log"
    if pres.is_file():
        shows = sum(1 for l in pres.read_text(encoding="utf-8").splitlines()
                    if l.startswith("presented ") and " zoom " in l)
    report(shows > 0, "zoomkeys: the map layer drawn in %d shows" % shows)
    # ring and ringref
    d = pmap_line(zk)
    mp = d.get("map", [])
    if len(mp) != 4 or mp[2] < 64 or mp[3] < 64:
        report(False, "zoomkeys: presentation-diag.log names no map client (%r)" % (mp,))
        return
    cx, cy, cw, ch = mp
    ring_pt = (M_K * cx + (M_K * cw) // 8, M_K * cy + (M_K * ch) // 2)
    view_pt = (M_K * cx + (M_K * cw * 5) // 8, M_K * cy + (M_K * ch) // 2)
    clicks = [(59400, 1, "hmouse ldown %d %d" % ring_pt), (59400, 2, "hmouse lup %d %d" % ring_pt),
              (59800, 1, "hmouse ldown %d %d" % view_pt), (59900, 1, "hmouse lup %d %d" % view_pt),
              (60200, 1, "zoom +7"),
              (60500, 1, "hmouse ldown %d %d" % view_pt), (60600, 1, "hmouse lup %d %d" % view_pt)]
    keys = [(t, 1, f) for t, f in PLAIN_KEYS]
    ring_in = WORK / "s3-host-ring.hostinput"
    ring_lines = write_rows(ring_in, script_rows + clicks + keys,
                            "S3 in host form at -1: a ring click, in-view clicks at -1 and +1, plain keys")
    ring, rc_ring = execute(variant, "ring", ring_in, ms, extra + M_HOST + SM_MARKS + ["--zoom", "-7"])
    a = trace(ring)
    if a is None:
        report(False, "ring: no run.log, events.log or coreinput.log (exit %d)" % rc_ring)
        return
    posts = mouse_posts(a)
    shape = [m for m, _x, _y, _t in posts]
    want = ["0200", "0201", "0202", "0201", "0202", "0201", "0202"]
    report(shape == want and posts[0][1:3] == posts[1][1:3] == posts[2][1:3] and
           posts[0][3] == posts[1][3] == posts[2][3],
           "ring: posted %s (the ring click's move, press and release at one point and one sync, then the "
           "in-view clicks)" % " ".join("%s(%d,%d)" % (m, x, y) for m, x, y, _t in posts))
    marks = [l.split() for l in a["events"] if " mark " in l and ("smclick" in l or "smcentre" in l)]
    ring_us = posts[1][3] if len(posts) > 1 else -1
    report(len(marks) == 2 and all(int(m[3]) >= ring_us for m in marks),
           "ring: the small-map branch ran after the ring press (PollMouseClick 1108:010B, "
           "CenterMapOnSmMapClick, FlushInputEvents; events.log marks at %s us)" % (
               ", ".join(m[3] for m in marks) or "-"))
    pd = pmap_line(ring)
    report(pd.get("ring_press") == [1] and pd.get("ring_refused") == [0],
           "ring: presentation-diag ring_press %s ring_refused %s" % (pd.get("ring_press"), pd.get("ring_refused")))
    hr = host_rows(ring)
    key_lines = {n for n, f in ring_lines.items() if any(f == g for _t, g in PLAIN_KEYS)}
    key_rows = [r for r in hr if r[0] in key_lines]
    downs = [l for l in a["coreinput"] if " msg 0100 " in l and
             any(" wparam 00%s " % vk in l for vk in ("BB", "BD", "30"))]
    report(len(key_rows) == len(PLAIN_KEYS) and all(r[2] >= 1 and r[3] == "none" for r in key_rows) and
           len(downs) == 3,
           "ring: plain =, - and 0 reached the game (%d lines with events, %d WM_KEYDOWN posted)" % (
               sum(1 for r in key_rows if r[2] >= 1), len(downs)))
    if shape != want:
        return
    # ringref: the same posts made by unzoomed clicks at the same times
    def host(pt):
        return M_K * pt[1] + 1, M_K * pt[2] + 1
    refs = [(59400, 1, "hmouse move %d %d" % host(posts[0])), (59400, 2, "hmouse ldown %d %d" % host(posts[1])),
            (59400, 3, "hmouse lup %d %d" % host(posts[2])),
            (59800, 1, "hmouse ldown %d %d" % host(posts[3])), (59900, 1, "hmouse lup %d %d" % host(posts[4])),
            (60500, 1, "hmouse ldown %d %d" % host(posts[5])), (60600, 1, "hmouse lup %d %d" % host(posts[6]))]
    ref_in = WORK / "s3-host-ringref.hostinput"
    write_rows(ref_in, script_rows + refs + keys, "S3 in host form unzoomed: the equivalent clicks")
    ref, rc_ref = execute(variant, "ringref", ref_in, ms, extra + M_HOST + SM_MARKS)
    b = trace(ref)
    if b is None:
        report(False, "ringref: no run.log, events.log or coreinput.log (exit %d)" % rc_ref)
        return
    diff = first_difference(b, a)
    report(diff is None and rc_ring == rc_ref,
           "ring equals ringref, the equivalent small-map and in-view clicks unzoomed (coreinput %d, frames "
           "%d, snapshot/result %d, events %d; exit %d)%s" % (
               len(a["coreinput"]), len(a["frames"]), len(a["state"]), len(a["events"]), rc_ring,
               "" if diff is None else ": first difference " + diff))
    d6d_runs(variant, rows, script_rows + clicks + keys, script_rows + refs + keys, ms, extra, plain_trace, report)
    # extension D6d (D6f: ringref's rows, for ringref-dos)


# ---- extension D6d (ext-d1-draft-D.md 16.5 in the DOS profile) ------------------------------------------------
D6D_SWITCH_MS = 40000                       # turn 1 (36,001 ms): in play, before the zoom chords at 50,500 ms


def d6d_rows(rows):
    """rows with the profile chord at D6D_SWITCH_MS; (all rows, the file lines of the chord)"""
    sw = [(D6D_SWITCH_MS + 10 * j, 900 + j, f) for j, f in enumerate(PROFILE)]
    allr = sorted(rows + sw)
    return allr, {2 + k for k, r in enumerate(allr) if r in sw}


def dos_zoom_shows(out):
    """presented.log's shows of the DOS profile with the zoom fields"""
    pres = out / "presented.log"
    if not pres.is_file():
        return 0
    return sum(1 for l in pres.read_text(encoding="utf-8").splitlines()
               if l.startswith("presented ") and " zoom " in l and " profile dos " in l)


def d6d_runs(variant, zk_rows, ring_rows, ref_rows, ms, extra, plain_trace, report):
    """zoomkeys-dos against plain, ring-dos against ringref-dos (extension D6f: ringref without the keys the DOS menu
    box consumes)"""
    rows, sw_lines = d6d_rows(list(zk_rows))
    path = WORK / "s3-host-zoomkeys-dos.hostinput"
    lines_ = write_rows(path, rows, "S3 in host form with the zoom chords and the wheel; the DOS profile from 40,000 ms")
    out, rc = execute(variant, "zoomkeys-dos", path, ms, extra + M_HOST)
    t = trace(out)
    diff = first_difference(plain_trace, t) if t is not None and plain_trace is not None else "no trace"
    report(diff is None, "zoomkeys-dos equals the plain run (exit %d)%s" % (
        rc, "" if diff is None else ": first difference " + diff))
    zoom_lines = {n for n, f in lines_.items() if n not in sw_lines and
                  any(f == g for _t, forms in ZOOM_EVENTS for g in forms)}
    hr = host_rows(out)
    got = [(n, lines_[n], ev, cmd) for n, _f, ev, cmd in hr if n in zoom_lines]
    bad = [g for g in got if g[2] != 0 or g[3] != expected_cmd(g[1])]
    chord = [(n, ev, cmd) for n, _f, ev, cmd in hr if n in sw_lines]
    report(len(got) == len(zoom_lines) and not bad and len(chord) == len(sw_lines) and
           all(ev == 0 for _n, ev, _c in chord) and sum(1 for _n, _e, c in chord if c == "profile") == 1,
           "zoomkeys-dos: %d chord and wheel lines `events 0` with their commands, the profile chord `cmd profile`%s" % (
               len(got), "" if not bad else ": line %d %r events %d cmd %s" % bad[0]))
    c = end_counts(out)
    shows = dos_zoom_shows(out)
    report(c.get("switches", 0) == 1 and c.get("refused", -1) == 0 and shows > 0,
           "zoomkeys-dos: one switch (profiles.log %s), the DOS layer drawn in %d shows" % (
               " ".join("%s %d" % kv for kv in c.items()), shows))
    rows, _sw = d6d_rows(list(ring_rows))
    path = WORK / "s3-host-ring-dos.hostinput"
    write_rows(path, rows, "S3 in host form at -1, the DOS profile from 40,000 ms: a ring click, in-view clicks, plain keys")
    out, rc = execute(variant, "ring-dos", path, ms, extra + M_HOST + SM_MARKS + ["--zoom", "-7"])
    a = trace(out)
    # extension D6f: the DOS menu box of dialog 136 (opened by `=`) consumes `-` and `0`; the reference lacks them
    box_keys = {(t, f) for t, f in PLAIN_KEYS if t >= 69300}
    ref_in = WORK / "s3-host-ringref-dos.hostinput"
    write_rows(ref_in, [r for r in ref_rows if (r[0], r[2]) not in box_keys],
               "S3 in host form unzoomed: ringref without the - and 0 the DOS menu box consumes (extension D6f)")
    ref, rc_ref = execute(variant, "ringref-dos", ref_in, ms, extra + M_HOST + SM_MARKS)
    ref_trace = trace(ref)
    diff = first_difference(ref_trace, a) if a is not None and ref_trace is not None else "no trace"
    report(diff is None and rc == rc_ref, "ring-dos equals ringref-dos (exit %d)%s" % (
        rc, "" if diff is None else ": first difference " + diff))
    dec = [d for d in adapt_log(out) if d["kind"] == "decide" and 69000000 <= int(d.get("virtual_us", "0")) < 70000000]
    box = [ev for ev in (a or {}).get("events", []) if " dialog 88 " in ev and 69000000 <= int(ev.split()[3]) < 69300000]
    report([(d.get("row"), d.get("dec")) for d in dec] == [("I-play/key", "pass"), ("I-menu/key", "consume"),
                                                           ("I-menu/key", "consume")] and len(box) == 1,
           "ring-dos (extension D6f): `=` passed (I-play/key) and opened dialog 136 (%d), `-` and `0` consumed by the "
           "DOS menu box (%s)" % (len(box), " ".join("%s/%s" % (d.get("row"), d.get("dec")) for d in dec) or "-"))
    pd = pmap_line(out)
    c = end_counts(out)
    shows = dos_zoom_shows(out)
    report(pd.get("ring_press") == [1] and pd.get("ring_refused") == [0] and c.get("switches", 0) == 1 and
           c.get("refused", -1) == 0 and shows > 0,
           "ring-dos: ring_press %s ring_refused %s in the DOS profile, one switch, the DOS layer drawn in %d shows" % (
               pd.get("ring_press"), pd.get("ring_refused"), shows))
# ---- end of extension D6d ----


# ---- extension D6f (ext-d1-draft-C.md C.12.8, C.15.4 case 13): the A canvas's rows in play ------------------------------
D6F_MS = 60000                              # S3's lines to its Space at 58,000 ms
D6F_T = 55500                               # in play, no dialog (S3's Return at 55,000 ms closed the last one)
# host-form keys (press, release): F1 and F7 (no character), Ctrl and the digits under it (TranslateMessage gives none),
# Alt and the letters under it (WM_SYSCHAR's character), and the menu loop's letters
F6_KEYS = {"F1": ("hkey down 70 3B", "hkey up 70 3B"), "F7": ("hkey down 76 41", "hkey up 76 41"),
           "Ctrl": ("hkey down 11 1D ctrl", "hkey up 11 1D"), "1": ("hkey down 31 02 ctrl", "hkey up 31 02"),
           "7": ("hkey down 37 08 ctrl", "hkey up 37 08"), "Alt": ("hkey down 12 38 alt", "hkey up 12 38"),
           "V": ("hkey down 56 2F alt ch 76", "hkey up 56 2F"), "H": ("hkey down 48 23 alt ch 68", "hkey up 48 23"),
           "W": ("hkey down 57 11 alt ch 77", "hkey up 57 11"), "F": ("hkey down 46 21 alt ch 66", "hkey up 46 21"),
           "O": ("hkey down 4F 18 alt ch 6F", "hkey up 4F 18"), "U": ("hkey down 55 16 alt ch 75", "hkey up 55 16"),
           "g": ("hkey down 47 22 ch 67", "hkey up 47 22"), "Escape": ("hkey down 1B 01 ch 1B", "hkey up 1B 01"),
           "Return": ("hkey down 0D 1C ch 0D", "hkey up 0D 1C"), "E": ("hkey down 45 12 alt ch 65", "hkey up 45 12"),
           # O1: Ctrl+T, Ctrl+L, Ctrl+R, Ctrl+Q (MENU 128's Tax Rate, Luxuries Rate, Revolution, Quit; no character)
           "T": ("hkey down 54 14 ctrl", "hkey up 54 14"), "L": ("hkey down 4C 26 ctrl", "hkey up 4C 26"),
           "R": ("hkey down 52 13 ctrl", "hkey up 52 13"), "Q": ("hkey down 51 10 ctrl", "hkey up 51 10"),
           "G": ("hkey down 47 22 alt ch 67", "hkey up 47 22"),       # Alt+G: the GAME menu (R:0403:3B72)
           # extension D6fS-b: the letters without Alt, Down and Up
           "o": ("hkey down 4F 18 ch 6F", "hkey up 4F 18"), "u": ("hkey down 55 16 ch 75", "hkey up 55 16"),
           "Down": ("hkey down 28 150", "hkey up 28 150"), "Up": ("hkey down 26 148", "hkey up 26 148")}
F6_WORLD = 4                                # the World title: MENU 128's fifth popup (File, Edit, Orders, Advisors, World)
F6_ROW = 2                                  # the World drop-down's row 2: Civilization Score (503)


def f6_key(t, k, dt=50):
    return [("at", t, F6_KEYS[k][0]), ("at", t + dt, F6_KEYS[k][1])]


def f6_pair(t, k):
    """a produced key: press and release at the user's action's time"""
    return [("at", t, F6_KEYS[k][0]), ("at", t, F6_KEYS[k][1])]


def f6_alt(t, k):
    """Alt held around k (the press at t, k at t + 50, k's release at t + 100, Alt's at t + 150)"""
    return [("at", t, F6_KEYS["Alt"][0])] + f6_key(t + 50, k) + [("at", t + 150, F6_KEYS["Alt"][1])]


def f6_click(t, pt, dt=50):
    return [("at", t, "hmouse ldown %d %d" % pt), ("at", t + dt, "hmouse lup %d %d" % pt)]


def f6_help(t):
    """Help > Game Help through the Windows menu (the Windows graphics): Alt+H, then g in the loop"""
    return f6_alt(t, "H") + f6_key(t + 500, "g")


def f6_msgbox(t):
    """extension D6fS-b: the Game Help message box opened in the Windows graphics (the Help menu has no DOS form) and
    shown in the DOS graphics from t + 900 (the script commands `profile windows` and `profile dos`: two more profile
    switches, no change of the core's run, P0)"""
    return [("at", t, "profile windows")] + f6_help(t + 50) + [("at", t + 900, "profile dos")]


def f6_rows(script_rows, dos, actions):
    """S3's lines (first at equal times), the profile chord at 40,000 ms in the DOS form, the case's actions"""
    return list(script_rows) + (d_chord(D6D_SWITCH_MS) if dos else []) + actions


def preskin(out):
    """presentation-diag.log's `preskin` line: {name: [values]} (the titles' l and r in order)"""
    path = out / "presentation-diag.log"
    line = ""
    if path.is_file():
        line = next((l for l in path.read_text(encoding="utf-8", errors="replace").splitlines()
                     if " preskin " in l or l.startswith("preskin ")), "")
    w = line.split()
    if "preskin" not in w:
        return {}
    w = w[w.index("preskin") + 1:]
    d = {}
    for k in range(0, len(w) - 1, 2):
        try:
            d.setdefault(w[k], []).append(int(w[k + 1]))
        except ValueError:
            return {}
    return d


def f6_row(one, p, k):
    """the A point in row k of the DOS box p (preskin's drop_ or abox_ places)"""
    x = one[p + "ax"] + 2 * (one[p + "x"] + 12) + 1
    y = one[p + "ay"] + 2 * (4 + one[p + "h"] * (one[p + "first"] + k) + one[p + "h"] // 2) + 1
    return x, y


def f6_zone(one, dos_x):
    """extension D6fS-b: the A point of the DOS bar at DOS x (the bar at 2x from its top-left, its row 4)"""
    return one["bar_l"] + 2 * dos_x + 1, one["bar_t"] + 2 * 4 + 1


F6_WORLD_X = 200                            # extension D6fS-b: a DOS x in WORLD's zone (184..239, ruling 3)


def f6_points(cal, mp):
    """the calibration's points: the WORLD zone of the DOS bar (extension D6fS-b; before it the Windows World title),
    the World title's middle x (where the zone's press goes), the World drop-down's row F6_ROW, the message box's row 0
    and a point of the map client off the message box (its DOS box's extent from the layout); None when a place is
    missing"""
    one = {k: v[0] for k, v in cal.items() if v}
    tl, tr = cal.get("title_l", []), cal.get("title_r", [])
    if one.get("bar_on") != 1 or len(tl) <= F6_WORLD or len(tr) <= F6_WORLD or one.get("drop_h", 0) <= 0 or \
            one.get("abox_id", 0) == 0 or one.get("abox_h", 0) <= 0 or len(mp) != 4:
        return None
    title = f6_zone(one, F6_WORLD_X)
    title_x = tl[F6_WORLD] + (tr[F6_WORLD] - tl[F6_WORLD]) // 2
    drop = f6_row(one, "drop_", F6_ROW)
    ok = f6_row(one, "abox_", 0)
    right = one["abox_ax"] + 2 * (one["abox_right"] + 3)
    bottom = one["abox_ay"] + 2 * (4 + one["abox_h"] * (one["abox_first"] + one["abox_rows"]) + 6)
    if one.get("abox_w", 0) > 0 and one.get("abox_hh", 0) > 0:
        right = max(right, one["abox_ax"] + one["abox_w"])      # the element's whole extent (since D6fS-a its content's)
        bottom = max(bottom, one["abox_ay"] + one["abox_hh"])
    cx, cy, cw, ch = mp
    off = (cx + 24, cy + ch - 24)
    if one["abox_ax"] <= off[0] < right and one["abox_ay"] <= off[1] < bottom:
        off = (cx + cw - 24, cy + ch - 24)
    return {"title": title, "title_x": title_x, "corner": (one["drop_popup_l"], one["drop_popup_t"]), "drop": drop,
            "ok": ok, "off": off}


def subsequence(got, want):
    it = iter(got)
    return all(any(g == w for g in it) for w in want)


def f6_replay(tr, times, end_ms):
    """extension D6fS-b: the Windows form of a DOS-form run: every message its syncs posted from times[0] to end_ms
    (coreinput.log), as the host-form line that posts it, at the latest of the actions' times (ms) at or before it (the
    sync that took the action's input); keys with their scan code, character and Alt context, Ctrl held as the host's
    state"""
    rows = []
    ctrl = False
    for l in (tr or {}).get("coreinput", []):
        w = l.split()
        if len(w) < 15 or w[0] != "post" or w[3] != "msg":
            continue
        us = int(w[2])
        if us < times[0] * 1000 or us >= end_ms * 1000:
            continue
        at = max(t for t in times if t * 1000 <= us)
        msg, wp, lp = int(w[4], 16), int(w[6], 16), int(w[8], 16)
        x, y, ch = int(w[10]), int(w[12]), int(w[14], 16)
        scan = ((lp >> 16) & 0xFF) | (0x100 if lp & 0x01000000 else 0)
        if msg in (0x100, 0x104):
            text = "hkey down %02X %X%s%s%s%s" % (wp & 0xFF, scan, " ch %02X" % ch if ch else "",
                                                 " repeat" if lp & 0x40000000 else "",
                                                 " alt" if lp & 0x20000000 else "",
                                                 " ctrl" if ctrl or (wp & 0xFF) == 0x11 else "")
            ctrl = ctrl or (wp & 0xFF) == 0x11
        elif msg in (0x101, 0x105):
            text = "hkey up %02X %X" % (wp & 0xFF, scan)
            ctrl = ctrl and (wp & 0xFF) != 0x11
        elif msg in (0x200, 0x201, 0x202, 0x204, 0x205):
            text = "hmouse %s %d %d" % ({0x200: "move", 0x201: "ldown", 0x202: "lup", 0x204: "rdown",
                                          0x205: "rup"}[msg], x, y)
        else:
            continue
        rows.append(("at", at, text))
    return rows


def d6f_runs(variant, lines, extra, report):
    """extension D6f's pairs in play (C.12.8, C.15.4 case 13)"""
    script_rows = [("at", t, form) for t, form in lines if t < D6F_MS]
    zoom = ["--zoom", "-7"]
    T = D6F_T
    cases = {
        "f6-fkey": (f6_key(T, "F1") + f6_key(T + 1000, "Escape") + f6_key(T + 1500, "F7") + f6_key(T + 2000, "Escape"),
                    [("at", T, F6_KEYS["Ctrl"][0]), ("at", T, F6_KEYS["1"][0]), ("at", T, F6_KEYS["1"][1]),
                     ("at", T, F6_KEYS["Ctrl"][1])] + f6_key(T + 1000, "Escape") +
                    [("at", T + 1500, F6_KEYS["Ctrl"][0]), ("at", T + 1500, F6_KEYS["7"][0]),
                     ("at", T + 1500, F6_KEYS["7"][1]), ("at", T + 1500, F6_KEYS["Ctrl"][1])] +
                    f6_key(T + 2000, "Escape"),
                    ["I-play/fkey", "I-play/fkey"], []),
        # extension D6fS-b: the user's Alt consumed (I-play/dead): Alt around the path's first letter
        "f6-sound": (f6_alt(T, "V"),
                     [("at", T + 50, F6_KEYS["Alt"][0])] + f6_pair(T + 50, "F") + [("at", T + 50, F6_KEYS["Alt"][1])] +
                     f6_pair(T + 50, "o") + f6_pair(T + 50, "u"),
                     ["I-play/dead", "I-play/sound"], []),
    }
    # the World drop-down last: presentation-diag's `preskin` keeps the last level-1 drop-down's place
    cal_rows = f6_rows(script_rows, True, f6_msgbox(T) + f6_key(T + 1200, "Return") + f6_alt(T + 1500, "W") +
                       f6_key(T + 2000, "Escape") + f6_key(T + 2200, "Escape"))

    def run_one(job):
        name, rows, opts = job
        path = WORK / ("%s.hostinput" % name)
        d_write(path, rows, name)
        out, rc = execute(variant, name, path, D6F_MS, extra + opts)
        return name, out, rc

    jobs = [("f6-cal", cal_rows, zoom)]
    for name, (dos, win, _rows, opts) in cases.items():
        jobs += [(name + "-dos", f6_rows(script_rows, True, dos), opts),
                 (name + "-win", f6_rows(script_rows, False, win), opts)]
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res = {n: (o, rc) for n, o, rc in ex.map(run_one, jobs)}
    cal_out = res["f6-cal"][0]
    cal = preskin(cal_out)
    pts = f6_points(cal, pmap_line(cal_out).get("map", []))
    cal_rows_got = d_info(cal_out, trace(cal_out))["rows"]
    report(pts is not None and cal.get("drop_sets", [0])[0] >= 1 and cal.get("a_sets", [0])[0] >= 1 and
           cal.get("bar_draws", [0])[0] >= 1 and cal.get("drop_rows", [0])[0] == 6 and
           subsequence(cal_rows_got, ["I-menu/msgbox-key", "I-play/dead", "I-play/game", "I-menubar/escape",
                                      "I-play/key"]),
           "f6-cal: the DOS bar (%d draws), the DOS WORLD drop-down (%d sets, the last with %d rows: DOS WORLD's six, "
           "D6fS-b) and the Game Help message box on the A canvas (%d sets) placed; points %s" % (
               cal.get("bar_draws", [0])[0], cal.get("drop_sets", [0])[0], cal.get("drop_rows", [0])[0],
               cal.get("a_sets", [0])[0], pts))
    if pts is not None:
        cases["f6-menu"] = (f6_click(T, pts["title"]) + f6_click(T + 500, pts["drop"]) + f6_key(T + 1500, "Escape"),
                            None, ["I-menubar/title", "I-menubar/press"], [])
        cases["f6-drag"] = (f6_msgbox(T) + [("at", T + 1200, "hmouse ldown %d %d" % pts["ok"]),
                                            ("at", T + 1250, "hmouse move %d %d" % pts["off"]),
                                            ("at", T + 1300, "hmouse lup %d %d" % pts["off"])] +
                            f6_key(T + 2000, "Return"),
                            f6_help(T + 50) + f6_key(T + 2000, "Return"),
                            ["I-menu/msgbox-press", "I-menu/msgbox-other", "I-menu/msgbox-key"], zoom)
        jobs = [("f6-menu-dos", f6_rows(script_rows, True, cases["f6-menu"][0]), []),
                ("f6-drag-dos", f6_rows(script_rows, True, cases["f6-drag"][0]), zoom),
                ("f6-drag-win", f6_rows(script_rows, False, cases["f6-drag"][1]), zoom)]
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
            res.update({n: (o, rc) for n, o, rc in ex.map(run_one, jobs)})
        menu_dos = trace(res["f6-menu-dos"][0])
        info = d_info(res["f6-menu-dos"][0], menu_dos)
        presses = info["clicks"]
        lups = [(int(w[10]), int(w[12])) for w in (l.split() for l in (menu_dos or {}).get("coreinput", []))
                if len(w) >= 13 and w[4] == "0202"]
        if len(presses) == 2:
            win = f6_replay(menu_dos, [T, T + 50, T + 500, T + 550, T + 1500, T + 1550], F6B_END)
            cases["f6-menu"] = (cases["f6-menu"][0], win, cases["f6-menu"][2], [])
            name, out, rc = run_one(("f6-menu-win", f6_rows(script_rows, False, win), []))
            res[name] = (out, rc)
        report(len(presses) == 2 and len(lups) >= 2 and presses[0][0] == pts["title_x"] and
               lups[0][0] == pts["title_x"] and presses[1] == pts["corner"] and lups[1] != pts["drop"] and
               lups[1] != pts["corner"],
               "f6-menu: the WORLD zone's press and release posted at the World title (x %d: %s, %s), the DOS row's press "
               "at the popup's corner %s (%s: on no item) and its release %s at the Windows item (D6fS-b)" % (
                   pts["title_x"], presses[0] if presses else "-", lups[0] if lups else "-", pts["corner"],
                   presses[1] if len(presses) > 1 else "-", lups[1] if len(lups) > 1 else "-"))
    for name, (_dos, _win, want, _opts) in cases.items():
        if name + "-dos" not in res or name + "-win" not in res:
            report(False, "%s: no Windows-form pair" % name)
            continue
        a_out, rc_a = res[name + "-dos"]
        b_out, rc_b = res[name + "-win"]
        a, b = trace(a_out), trace(b_out)
        info = d_info(a_out, a)
        diff = first_difference(a, b) if a is not None and b is not None else "no trace"
        report(diff is None and rc_a == rc_b,
               "%s equals its Windows-form pair (coreinput %d, frames %d, events %d; exit %d)%s" % (
                   name, len((a or {}).get("coreinput", [])), len((a or {}).get("frames", [])),
                   len((a or {}).get("events", [])), rc_a, "" if diff is None else ": first difference " + diff))
        c = end_counts(a_out)
        sw = 3 if name == "f6-drag" else 1        # extension D6fS-b: f6_msgbox's two switches
        report(subsequence(info["rows"], want) and c.get("switches", 0) == sw and c.get("refused", -1) == 0,
               "%s: the DOS-form run's decisions include %s (%d switch%s: profiles.log %s)" % (
                   name, " ".join(want), sw, "" if sw == 1 else "es", " ".join("%s %d" % kv for kv in c.items())))
        if name == "f6-drag":
            posted = [l for l in (a or {}).get("coreinput", []) if " msg 0201 " in l or " msg 0202 " in l]
            report(not posted, "f6-drag (C.15.4 case 13): no click posted for the drag from the DOS row over the map "
                   "layer (%d button messages)" % len(posted))
    f6_escape(variant, script_rows, extra, report, run_one)
    f6_zcover(variant, script_rows, extra, report)


def f6_ctrl(t, k):
    """Ctrl held around k (the press at t, k at t + 50, k's release at t + 100, Ctrl's at t + 150)"""
    return [("at", t, F6_KEYS["Ctrl"][0])] + f6_key(t + 50, k) + [("at", t + 150, F6_KEYS["Ctrl"][1])]


F6_ESC = {"f6-taxesc": (("T",), "the tax rate", ("g_taxRate", "g_scienceRate")),
          "f6-luxesc": (("L",), "the luxuries rate", ("g_taxRate", "g_scienceRate")),
          "f6-revesc": (("R",), "the revolution question", ("g_government",)),
          "f6-quitesc": (("Q",), "the quit question (command 115's, 1048:0278)", ("g_quitRequested",)),
          "f6-retesc": (("Retire",), "the retire question (command 114's key 0x171, 11F0:401A)",
                        ("g_quitRequested",))}
F6_INPUT_GLOBALS = ("g_lastClickedControl", "g_msg")    # the input's own record: the control clicked, the last message


def f6_open(t, keys, dos=False):
    """the box's opening at t, the same in both forms: Ctrl+keys[0]; for Retire File > Retire by its menu path (Alt
    held, F and E, MENU 128's "R&etire": command 114, g_quitRequested 2 and the key 0x171, whose handling asks the
    question at 11F0:401A); extension D6fS-b: Alt+F is no DOS key, so the DOS form opens it in the Windows graphics
    (`profile windows` before, `profile dos` after: two more switches)"""
    if keys[0] == "Retire":
        path = [("at", t, F6_KEYS["Alt"][0])] + f6_pair(t + 50, "F") + f6_pair(t + 50, "E") + [
            ("at", t + 150, F6_KEYS["Alt"][1])]
        return [("at", t - 300, "profile windows")] + path + [("at", t + 500, "profile dos")] if dos else path
    return f6_ctrl(t, keys[0])


def f6_esc_at(keys):
    """the Escape's time: 1,000 ms after the opening"""
    return D6F_T + 1000


def snap_globals(out, tr):
    """{global: its sha256} of the run's last state snapshot (<out>/<snapshot>.txt's `global` lines), or None"""
    snaps = [l.split() for l in (tr or {}).get("state", []) if l.startswith("snapshot ")]
    if not snaps or len(snaps[-1]) < 2:
        return None
    p = pathlib.Path(out) / (snaps[-1][1] + ".txt")
    if not p.is_file():
        return None
    g = {}
    for l in p.read_text(encoding="utf-8", errors="replace").splitlines():
        f = l.split()
        if len(f) >= 6 and f[0] == "global" and f[-2] == "sha256":
            g[f[1]] = f[-1]
    return g or None


def f6_escape(variant, script_rows, extra, report, run_one):
    """O1 (the orchestrator's direction of 2026-10-16): Escape on the tax, luxuries, revolution, quit and retire boxes
    in play.  The box opens at D6F_T (its Ctrl key or Retire's menu path, both forms); the DOS form's Escape
    (f6_esc_at) clicks the row selected at the opening, then Return
    (I-menu/escape-row).  Its Windows-form pair clicks there and presses Return at the same syncs; a third run (DOS
    form) presses only Return at that sync (the opening row chosen by the core's own key); a fourth (DOS form, shared)
    opens no box.  The Escape run equals its pair (traces); at the end its game memory equals the Return run's in
    every global but the input's own record (F6_INPUT_GLOBALS: the control clicked, the last message), and the box's
    globals (the rates, the government, the quit request) equal the run without a box (no change); the box is gone
    before S3's Space at 58,000 ms (that key is not the box's)"""
    T = D6F_T
    jobs = [(name + "-dos", f6_rows(script_rows, True, f6_open(T, keys, True) + f6_key(f6_esc_at(keys), "Escape")),
             []) for name, (keys, _what, _g) in F6_ESC.items()]
    jobs.append(("f6-nobox", f6_rows(script_rows, True, []), []))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res = {n: (o, rc) for n, o, rc in ex.map(run_one, jobs)}
    jobs = []
    infos = {}
    for name, (keys, _what, _g) in F6_ESC.items():
        out, _rc = res[name + "-dos"]
        tr = trace(out)
        info = d_info(out, tr)
        infos[name] = (info, tr)
        if info["rel"] and info["clicks"]:
            ret = d_pair("sync", info["rel"][0], "Return")
            jobs.append((name + "-win", f6_rows(script_rows, False, f6_open(T, keys) + d_click_at(info, f6_esc_at(keys)) +
                                                ret), []))
            jobs.append((name + "-ret", f6_rows(script_rows, True, f6_open(T, keys, True) + ret), []))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res.update({n: (o, rc) for n, o, rc in ex.map(run_one, jobs)})
    gn = snap_globals(res["f6-nobox"][0], trace(res["f6-nobox"][0]))
    for name, (_k, what, box_globals) in F6_ESC.items():
        info, a = infos[name]
        if name + "-win" not in res:
            report(False, "%s: the DOS-form run produced no click and release sync (decisions %s)" % (
                name, " ".join(r or "-" for r in info["rows"][-4:])))
            continue
        b = trace(res[name + "-win"][0])
        r = trace(res[name + "-ret"][0])
        diff = first_difference(a, b) if a is not None and b is not None else "no trace"
        report(diff is None and res[name + "-dos"][1] == res[name + "-win"][1],
               "%s equals its Windows-form pair (coreinput %d, frames %d, events %d)%s" % (
                   name, len((a or {}).get("coreinput", [])), len((a or {}).get("frames", [])),
                   len((a or {}).get("events", [])), "" if diff is None else ": first difference " + diff))
        ad = [d for d in adapt_log(res[name + "-dos"][0]) if d["kind"] == "decide"]
        esc = [d for d in ad if d.get("row") == "I-menu/escape-row"]
        space = [d.get("row") for d in ad if int(d.get("virtual_us", "0")) >= 58000000]
        c = end_counts(res[name + "-dos"][0])
        sw = 3 if name == "f6-retesc" else 1      # extension D6fS-b: f6_open's two switches
        report(len(esc) == 1 and space and not space[0].startswith("I-menu/") and c.get("switches", 0) == sw,
               "%s: Escape on %s decided I-menu/escape-row (%d), the click on core item control %s, Return at sync %s; "
               "the box gone at 58,000 ms (S3's Space: %s)" % (
                   name, what, len(esc), info["clicks"][0] if info["clicks"] else "-",
                   info["rel"][0] if info["rel"] else "-", space[0] if space else "-"))
        ga = snap_globals(res[name + "-dos"][0], a)
        gr = snap_globals(res[name + "-ret"][0], r)
        other = (sorted(k for k in set(ga) | set(gr) if k not in F6_INPUT_GLOBALS and ga.get(k) != gr.get(k))
                 if ga and gr else None)
        report(other == [],
               "%s: at the end the game's memory equals the Return run's (the opening row chosen by the core's own key) "
               "in %s globals but the input's own record (%s)%s" % (
                   name, len(ga) - len(F6_INPUT_GLOBALS) if ga else "no", ", ".join(F6_INPUT_GLOBALS),
                   "" if other == [] else ": differs in " + (" ".join(other[:8]) if other else "no snapshot")))
        same = [g for g in box_globals if ga and gn and ga.get(g) is not None and ga.get(g) == gn.get(g)]
        report(len(same) == len(box_globals),
               "%s: no change: %s at the end as in the run without a box (%s)" % (
                   name, ", ".join(box_globals),
                   "equal" if len(same) == len(box_globals) else "differ: " + " ".join(
                       g for g in box_globals if g not in same)))


def read_bmp(path):
    """(w, h, rows of (r, g, b)) of a 24- or 8-bit BMP written by the harness, or None"""
    import struct
    if not path.is_file():
        return None
    b = path.read_bytes()
    off = struct.unpack_from("<I", b, 10)[0]
    w, h = struct.unpack_from("<ii", b, 18)
    bpp = struct.unpack_from("<H", b, 28)[0]
    flip = h > 0
    h = abs(h)
    pal = None
    if bpp == 8:
        ncol = struct.unpack_from("<I", b, 46)[0] or 256
        pal = [(b[54 + 4 * i + 2], b[54 + 4 * i + 1], b[54 + 4 * i]) for i in range(ncol)]
    elif bpp != 24:
        return None
    stride = ((w * bpp // 8) + 3) & ~3
    rows = []
    for y in range(h):
        r = b[off + (h - 1 - y if flip else y) * stride:][:stride]
        rows.append([(r[3 * x + 2], r[3 * x + 1], r[3 * x]) for x in range(w)] if bpp == 24 else
                    [pal[r[x]] for x in range(w)])
    return w, h, rows


def f6_zcover(variant, script_rows, extra, report):
    """the zoom layer's z order (the orchestrator's direction of 2026-10-16): the tax box (Ctrl+T) at -1 and +1 and
    the GAME drop-down (Alt+G) at -1 over the map in the DOS graphics.  --dump-presented: the last view (the host view
    with the layer) equals the last A frame (tick) on every pixel of the DOS element inside the map client (no layer
    pixel over it), the layer is drawn elsewhere on the client.  Extension D6fS-a (Choice D6f-6 reversed): the box is
    as large as its content and smaller than its Windows dialog, which the covers hide: on the dialog's part of the
    client beside the box the last view shows the zoomed map as before the box opened (each pixel as one of the last
    six views before F6S_T), and none of the dialog; where the A frame differs from those views the layer is what is
    shown (at -1 in this layout the layer and the A frame agree there).  The 640x480 view shows the 640x480 A frame at
    1:1"""
    T = D6F_T
    cases = [("f6-zcover-m1", f6_ctrl(T, "T"), "-7", "abox_"), ("f6-zcover-p1", f6_ctrl(T, "T"), "+7", "abox_"),
             ("f6-zcover-menu", f6_alt(T, "G"), "-7", "drop_")]

    def run_z(job):
        name, actions, level, _p = job
        path = WORK / ("%s.hostinput" % name)
        d_write(path, f6_rows(script_rows, True, actions), name)
        dump = BUILD / "harness" / variant / "adapt" / (name + "-dump")
        if dump.exists():
            shutil.rmtree(dump)
        out, rc = execute(variant, name, path, T + 2000, extra + ["--zoom", level, "--presented", "2", "--dump-presented", str(dump)])
        return name, out, rc, dump

    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as ex:
        res = list(ex.map(run_z, cases))
    for (name, _a, level, p), (_n, out, rc, dump) in zip(cases, res):
        cal = {k: v[0] for k, v in preskin(out).items() if v}
        mp = pmap_line(out).get("map", [])
        views = sorted(dump.glob("view-*.bmp")) if dump.is_dir() else []
        ticks = sorted(dump.glob("tick-*.bmp")) if dump.is_dir() else []
        v = read_bmp(views[-1]) if views else None
        t = read_bmp(ticks[-1]) if ticks else None
        ok = v is not None and t is not None and v[0] == t[0] == 640 and v[1] == t[1] == 480 and len(mp) == 4
        # extension D6fS-a: the views before the box (presented.log's zoomed shows, in the order of the view dumps)
        zt = []
        plog = out / "presented.log"
        for l in plog.read_text(encoding="utf-8", errors="replace").splitlines() if plog.is_file() else []:
            w = l.split()
            if w and w[0] == "presented" and "zoom" in w and "virtual_us" in w:
                zt.append(int(w[w.index("virtual_us") + 1]))
        idx = [i for i in range(len(views)) if zt[i] < T * 1000][-6:] if len(zt) == len(views) else []
        prior = [read_bmp(views[i]) for i in idx]
        prior = [b for b in prior if b is not None and b[0] == 640 and b[1] == 480]
        el = (cal.get(p + "ax", 0), cal.get(p + "ay", 0), cal.get(p + "ax", 0) + cal.get(p + "w", 0),
              cal.get(p + "ay", 0) + cal.get(p + "hh", 0))
        win = (cal.get("abox_win_l", 0), cal.get("abox_win_t", 0), cal.get("abox_win_r", 0), cal.get("abox_win_b", 0))
        same = differ = inside = beside = beside_layer = beside_other = beside_same = 0
        if ok and el[2] > el[0] and el[3] > el[1]:
            cx, cy, cw, ch = mp
            for y in range(max(cy, 0), min(cy + ch, 480)):
                for x in range(max(cx, 0), min(cx + cw, 640)):
                    if el[0] <= x < el[2] and el[1] <= y < el[3]:
                        inside += 1
                        same += v[2][y][x] == t[2][y][x]
                    else:
                        differ += v[2][y][x] != t[2][y][x]
                        if p == "abox_" and win[0] <= x < win[2] and win[1] <= y < win[3]:
                            beside += 1          # extension D6fS-a: the hidden dialog's part beside the box
                            was = [b[2][y][x] for b in prior]
                            beside_other += v[2][y][x] not in was
                            beside_layer += t[2][y][x] not in was      # the A frame differs: the layer shows there
                            beside_same += t[2][y][x] == v[2][y][x]    # extension D7g2: the A frame as the view
        # extension D6fS-a: the box is its content's size, its Windows dialog larger (hidden), the layer drawn beside it.
        # Extension D6fSd: the box stands at DOS's place (100, 80), no longer at the dialog's top-left (B16), so the
        # dialog's part beside it may lie on any side (extension D7g2: centred on the dialog, around it)
        # extension D7g2: the box centred on the dialog, the dialog's part around it may show the same map in the A
        # frame and the layer (beside_layer 0): then every such pixel of the A frame is one of the views' (no
        # Windows pixel either way)
        covers = p != "abox_" or (win[2] > win[0] and (win[0] < el[0] or win[1] < el[1] or win[2] > el[2] or
                                                       win[3] > el[3]) and beside > 0 and
                                  len(prior) > 0 and beside_other == 0 and
                                  (level == "-7" or beside_layer > 0 or beside_same == beside))
        report(ok and rc == 0 and inside > 0 and same == inside and differ > 0 and covers,
               "%s: the DOS %s at %s (A %d,%d..%d,%d) over the map at level %s: %d of its %d pixels in the client are "
               "the A frame's (none the layer's), the layer drawn on %d other client pixels; %s (%d views, %d ticks)" % (
                   name, "box" if p == "abox_" else "drop-down", p.rstrip("_"), el[0], el[1], el[2], el[3], level,
                   same, inside, differ,
                   ("its hidden Windows dialog %d,%d..%d,%d beside the box: of its %d client pixels %d not as in "
                    "the %d views before the box, %d where the A frame differs from them (the layer's) (D6fS-a)" % (
                        win + (beside, beside_other, len(prior), beside_layer))) if p == "abox_" else
                   "the drop-down as large as its content (D6fS-a)", len(views), len(ticks)))
        if dump.is_dir():
            shutil.rmtree(dump)                  # the dumps are large; the checked numbers are in the report
# ---- end of extension D6f ----
# ---- extension D6fS-a (docs/ext-D6fS-a-record.md; the user's report of 2026-10-17 and revision item 6) ---------------
# The boxes and drop-downs as large as their content, and no pixel of the Windows dialog, message box or popup the DOS
# graphics replace at any moment.  Each case opens a box in play in the DOS graphics (S3's lines, the profile chord at
# 40,000 ms) and closes it, with --tick-period-us 0 (every tick with damage shows: no frame the 16,667 us throttle would
# skip is lost) and --dump-presented, ending before S3's Space at 58,000 ms.  Its inputs are steps; a settled state is
# the presented A frames from F6S_SETTLE after a step to the next step (with the frame still shown then), from
# F6S_BEFORE before F6S_T to the first step (the message box's: with the Help drop-down open beside it, the screen its
# window's cover keeps), and from F6S_AFTER after the last step to the end.  Over the rectangles of the hidden Windows
# windows (the box's window, the popups with their shadows): every frame of a transition (F6S_SETTLE after a step,
# F6S_AFTER after the last) shows at every pixel a value some settled state shows there; while the box is open (the
# first settled state after the opening) the pixels beside the DOS element(s) are those of the screen before and after.
# The map's animation (blinking units, cycling colours) can show at a pixel the box covered a phase no settled frame
# caught there: a pixel where the map animates (within F6S_NEAR A pixels of one the input-free settled frames, before
# F6S_T and after the close, show changing) in one of the colours they show changing is accepted and counted apart.
# The Windows dialog, message box or popup covers far more than the map's animated places, with colours (its face,
# its title bar) the map does not animate there.  The element is as large as its content.
F6S_T = D6F_T                               # 55,500 ms: in play, no dialog
F6S_BEFORE = 450                            # ms before the first step: the "before" state (after S3's 55,000 ms Return)
F6S_SETTLE = 250                            # ms after a step: its transition
F6S_AFTER = 700                             # ms after the last step: the close's transition
F6S_MS = 57950                              # the run's end, before S3's Space at 58,000 ms
F6S_W = 640
F6S_H = 480
F6S_NEAR = 4                                # A pixels (2 DOS pixels) around a pixel the map animates
F6S_OPTS = ["--tick-period-us", "0", "--presented", "2"]
F6S_MSG_OPEN = F6S_T + 1100                 # extension D6fS-b: f6s-msgbox's box in the DOS graphics (f6_msgbox), settled
F6S_MSG_CLOSE = 56900                       # its Return


def f6s_cases():
    """{name: (kind, steps (ms), check the opening, the host-form actions, what)}: kind abox (a box on the A canvas:
    preskin abox_*), drop (the GAME drop-down: drop_*) or drop2 (also the Options drop-down at level 2: drop2_*); the
    first step opens the box, the last closes it (or leaves the menu loop)"""
    T = F6S_T
    C = 56300
    return {
        "f6s-tax-ret": ("abox", [T, C], True, f6_ctrl(T, "T") + f6_key(C, "Return"),
                        "the tax rate box (dialog 136, Ctrl+T) closed by Return"),
        "f6s-tax-esc": ("abox", [T, C], True, f6_ctrl(T, "T") + f6_key(C, "Escape"),
                        "the tax rate box (dialog 136, Ctrl+T) closed by Escape"),
        "f6s-lux-esc": ("abox", [T, C], True, f6_ctrl(T, "L") + f6_key(C, "Escape"),
                        "the luxuries rate box (dialog 136, Ctrl+L) closed by Escape"),
        "f6s-rev-esc": ("abox", [T, C], True, f6_ctrl(T, "R") + f6_key(C, "Escape"),
                        "the revolution question (dialog 145, Ctrl+R) closed by Escape"),
        # Help > Game Help opened in the Windows graphics (extension D6fS-b: f6_msgbox), shown in the DOS graphics from
        # T + 900: the settled open state from F6S_MSG_OPEN (the opening not checked: the Windows graphics before)
        "f6s-msgbox": ("abox", [F6S_MSG_CLOSE], False, f6_msgbox(T) + f6_key(F6S_MSG_CLOSE, "Return"),
                       "the Game Help message box (#MsgBox) closed by Return"),
        # extension D6fS-b: Escape ends the DOS menu (Alt down and up): one Escape
        "f6s-game": ("drop", [T, 56100], True, f6_alt(T, "G") + f6_key(56100, "Escape"),
                     "the GAME drop-down (Alt+G) closed by Escape (the menu ends)"),
        # extension D6fS-b: GAME, its Options row by the hotkey o, Return (the Options drop-down at level 2), Escape
        "f6s-options": ("drop2", [T, T + 300, T + 600, 56500], True,
                        f6_alt(T, "G") + f6_key(T + 300, "o") + f6_key(T + 600, "Return") + f6_key(56500, "Escape"),
                        "the GAME and Options drop-downs (Alt+G, o, Return: levels 1 and 2) closed by Escape (the menu "
                        "ends)"),
    }


def f6s_bmp(path):
    """a 640x480 24-bit tick dump's pixels: rows top-down, 3 bytes a pixel (B, G, R), no padding; None otherwise"""
    import struct
    if not path.is_file():
        return None
    b = path.read_bytes()
    if len(b) < 54:
        return None
    off = struct.unpack_from("<I", b, 10)[0]
    w, h = struct.unpack_from("<ii", b, 18)
    bpp = struct.unpack_from("<H", b, 28)[0]
    if w != F6S_W or abs(h) != F6S_H or bpp != 24:
        return None
    stride = (w * 3 + 3) & ~3
    rows = [b[off + (F6S_H - 1 - y if h > 0 else y) * stride:][:w * 3] for y in range(F6S_H)]
    return b"".join(rows)


def f6s_frames(out, dump, t0_us):
    """[(virtual_us, pixels)] of the tick dumps shown at or after t0_us, in order: the last dumps are the last tick and
    view shows of presented.log (in play every show of the DOS profile is a tick dump)"""
    times = []
    path = out / "presented.log"
    for l in path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []:
        w = l.split()
        if len(w) > 4 and w[0] == "presented" and w[2] in ("tick", "view") and w[3] == "virtual_us":
            times.append(int(w[4]))
    ticks = sorted(dump.glob("tick-*.bmp")) if dump.is_dir() else []
    got = []
    for k in range(1, min(len(times), len(ticks)) + 1):
        if times[-k] < t0_us:
            break
        px = f6s_bmp(ticks[-k])
        if px is None:
            break
        got.append((times[-k], px))
    return got[::-1]


def f6s_bad(frame, refs, within, skip=(), anim=None):
    """the pixels of frame inside the rectangles within (l, t, r, b) and outside the rectangles skip whose value no
    frame of refs has at that pixel: their count and bounding rectangle, or None; and (with anim, f6s_anim's colours
    and places) the count of those in an animated colour where the map animates, which are accepted (not in the first
    count)"""
    row = F6S_W * 3
    bad = 0
    box = None
    ani = 0
    for y in range(F6S_H):
        xs = [(max(l, 0), min(r, F6S_W)) for l, t, r, b in within if t <= y < b and r > l]
        if not xs:
            continue
        a = frame[y * row:(y + 1) * row]
        rr = [q[y * row:(y + 1) * row] for q in refs]
        if any(a == q for q in rr):
            continue
        for x0, x1 in xs:
            for x in range(x0, x1):
                v = a[3 * x:3 * x + 3]
                if any(v == q[3 * x:3 * x + 3] for q in rr):
                    continue
                if any(l <= x < r and t <= y < b for l, t, r, b in skip):
                    continue
                if anim is not None and anim[1][y * F6S_W + x] and v in anim[0]:
                    ani += 1
                    continue
                bad += 1
                box = (x, y, x + 1, y + 1) if box is None else (min(box[0], x), min(box[1], y), max(box[2], x + 1),
                                                                 max(box[3], y + 1))
    return (bad, box, ani) if anim is not None else (bad, box)


def f6s_anim(*seqs):
    """where and how the map animates in the frame sequences seqs: (the colours (3-byte values) that change between
    consecutive frames of a sequence, a F6S_W * F6S_H bytearray marking the pixels within F6S_NEAR of one that changes)"""
    row = F6S_W * 3
    cols = set()
    moved = set()
    for seq in seqs:
        for a, b in zip(seq, seq[1:]):
            for y in range(F6S_H):
                ra = a[y * row:(y + 1) * row]
                rb = b[y * row:(y + 1) * row]
                if ra == rb:
                    continue
                for x in range(F6S_W):
                    va = ra[3 * x:3 * x + 3]
                    vb = rb[3 * x:3 * x + 3]
                    if va != vb:
                        cols.add(va)
                        cols.add(vb)
                        moved.add((x, y))
    mask = bytearray(F6S_W * F6S_H)
    for x, y in moved:
        for yy in range(max(y - F6S_NEAR, 0), min(y + F6S_NEAR + 1, F6S_H)):
            x0 = max(x - F6S_NEAR, 0)
            x1 = min(x + F6S_NEAR + 1, F6S_W)
            mask[yy * F6S_W + x0:yy * F6S_W + x1] = b"\x01" * (x1 - x0)
    return frozenset(cols), mask, len(moved)


def f6s_state(frames, t0, t1):
    """the frames shown from t0 to t1 (us); none: the one still shown then (the last before t0)"""
    got = [f for t, f in frames if t0 <= t < t1]
    return got or [f for t, f in frames if t < t0][-1:]


def f6s_check(name, kind, steps, check_open, out, dump, report):
    """the case's checks (the block's comment) over the rectangles of the Windows windows the DOS graphics hide: the
    box's window (preskin abox_win_*), the popups with their shadows (popup*, popup2*)"""
    cal = {k: v[0] for k, v in preskin(out).items() if v}
    frames = f6s_frames(out, dump, (F6S_T - F6S_BEFORE - 1000) * 1000)
    us = [s * 1000 for s in steps]
    before = f6s_state(frames, (F6S_T - F6S_BEFORE) * 1000, us[0])
    shown = None
    if name == "f6s-msgbox":
        # extension D6fS-b: opened in the Windows graphics (f6_msgbox): the open state is the DOS graphics' from
        # F6S_MSG_OPEN to the close; the screen beside the box is checked against the screen after it only
        before = f6s_state(frames, F6S_MSG_OPEN * 1000, us[0])
        shown = before
    states = [f6s_state(frames, us[i] + F6S_SETTLE * 1000, us[i + 1]) for i in range(len(us) - 1)]
    after = f6s_state(frames, us[-1] + F6S_AFTER * 1000, 1 << 62)
    trans = [(t, f) for t, f in frames if
             any(us[i] <= t < us[i] + F6S_SETTLE * 1000 for i in range(0 if check_open else 1, len(us) - 1)) or
             us[-1] <= t < us[-1] + F6S_AFTER * 1000]
    p = "drop_" if kind.startswith("drop") else "abox_"
    if p == "abox_":
        hidden = [(cal.get("abox_win_l", 0), cal.get("abox_win_t", 0), cal.get("abox_win_r", 0),
                   cal.get("abox_win_b", 0))]
    else:
        hidden = [(cal.get("popup_l", 0), cal.get("popup_t", 0), cal.get("popup_r", 0), cal.get("popup_b", 0))]
        if kind == "drop2":
            hidden.append((cal.get("popup2_l", 0), cal.get("popup2_t", 0), cal.get("popup2_r", 0),
                           cal.get("popup2_b", 0)))
    els = [(cal.get(p + "ax", 0), cal.get(p + "ay", 0), cal.get(p + "ax", 0) + cal.get(p + "w", 0),
            cal.get(p + "ay", 0) + cal.get(p + "hh", 0))]
    if kind == "drop2":
        els.append((cal.get("drop2_ax", 0), cal.get("drop2_ay", 0), cal.get("drop2_ax", 0) + cal.get("drop2_w", 0),
                    cal.get("drop2_ay", 0) + cal.get("drop2_hh", 0)))
    if not before or not all(states) or not after or not trans or \
            not all(r > l and b > t for l, t, r, b in hidden + els):
        report(False, "%s: settled frames before %d, between the steps %s, after %d, transition frames %d (%d tick "
               "dumps); hidden %s, elements %s" % (name, len(before), [len(s) for s in states], len(after), len(trans),
                                                   len(frames), hidden, els))
        return
    refs = before + [f for s in states for f in s] + after
    anim = f6s_anim([f for t, f in frames if (F6S_T - F6S_BEFORE) * 1000 <= t < F6S_T * 1000], after)
    worst = (0, None, 0)
    total = 0
    tani = 0
    for t, f in trans:
        n, box, a = f6s_bad(f, refs, hidden, (), anim)
        total += n
        tani += a
        if n > worst[0]:
            worst = (n, box, t)
    report(total == 0,
           "%s: every frame of the %sclose (%d frames%s) shows over the hidden %s %s only what a settled state shows "
           "there (%d other pixels%s; %d in the map's %d animated colours where it animates, %d pixels)" % (
               name, "opening and the " if check_open else "", len(trans),
               "" if check_open else ", the opening not checked", "window" if p == "abox_" else "popups",
               " ".join("%d,%d..%d,%d" % h for h in hidden), total,
               "" if total == 0 else "; the most, %d in %d,%d..%d,%d, at %d us" % ((worst[0],) + worst[1] +
                                                                                  (worst[2],)), tani, len(anim[0]),
               anim[2]))
    hid = 0
    hani = 0
    hbox = None
    for f in (states[0] if shown is None else shown):
        n, box, a = f6s_bad(f, (before if shown is None else []) + after, hidden, els, anim)
        hid += n
        hani += a
        hbox = hbox or box
    report(hid == 0,
           "%s: while open (%d frames) the hidden %s show%s beside the DOS element%s %s only the screen before and "
           "after (%d other pixels%s; %d in the map's animated colours where it animates)" % (
               name, len(states[0] if shown is None else shown), "window" if p == "abox_" else "popups",
               "s" if p == "abox_" else "",
               "s" if len(els) > 1 else "", " ".join("%d,%d..%d,%d" % e for e in els), hid,
               "" if hbox is None else " in %d,%d..%d,%d" % hbox, hani))
    lines = cal.get(p + "first", -1) + cal.get(p + "rows", -1)
    w = 2 * (cal.get(p + "right", 0) - cal.get(p + "x", 0) + 3)
    h = 2 * (lines * cal.get(p + "h", 0) + 9)
    report(lines > 0 and cal.get(p + "w") == w and cal.get(p + "hh") == h,
           "%s: the DOS %s is as large as its content (%d lines of %d: %d x %d A pixels; the element %s x %s; the "
           "hidden %s %s)" % (
               name, "box" if p == "abox_" else "drop-down", lines, cal.get(p + "h", 0), w, h, cal.get(p + "w"),
               cal.get(p + "hh"), "window" if p == "abox_" else "popup", "%d,%d..%d,%d" % hidden[0]))


def d6fs_runs(variant, lines, extra, report):
    """extension D6fS-a's cases (f6s_cases), and P0: the tax case's run without --tick-period-us and --dump-presented
    equals it (the presentation's throttle never changes the core's run)"""
    script_rows = [("at", t, form) for t, form in lines if t < D6F_MS]
    cases = f6s_cases()

    def run_one(job):
        name, actions, opts, dumped = job
        path = WORK / ("%s.hostinput" % name)
        d_write(path, f6_rows(script_rows, True, actions), name)
        dump = BUILD / "harness" / variant / "adapt" / (name + "-dump")
        if dump.exists():
            shutil.rmtree(dump)
        out, rc = execute(variant, name, path, F6S_MS,
                          extra + opts + (["--dump-presented", str(dump)] if dumped else []))
        return name, out, rc, dump

    jobs = [(name, c[3], F6S_OPTS, True) for name, c in cases.items()]
    jobs.append(("f6s-tax-esc-p0", cases["f6s-tax-esc"][3], [], False))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res = {n: (o, rc, d) for n, o, rc, d in ex.map(run_one, jobs)}
    for name, (kind, steps, check_open, _a, what) in cases.items():
        out, rc, dump = res[name]
        c = end_counts(out)
        cal = {k: v[0] for k, v in preskin(out).items() if v}
        sw = 3 if name == "f6s-msgbox" else 1     # extension D6fS-b: f6_msgbox's two switches
        report(rc == 0 and c.get("switches", 0) == sw and cal.get("cover_opens", 0) >= 1 and
               cal.get("cover_releases", 0) >= 1,
               "%s: %s in the DOS graphics (exit %d, %d switch%s; covers opened %s, released %s, kept at %s core "
               "presents)" % (name, what, rc, sw, "" if sw == 1 else "es", cal.get("cover_opens"),
                              cal.get("cover_releases"), cal.get("cover_kept")))
        f6s_check(name, kind, steps, check_open, out, dump, report)
        if dump.is_dir():
            shutil.rmtree(dump)                  # the dumps are large; the checked numbers are in the report
    a = trace(res["f6s-tax-esc"][0])
    b = trace(res["f6s-tax-esc-p0"][0])
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and res["f6s-tax-esc"][1] == res["f6s-tax-esc-p0"][1],
           "f6s-tax-esc with --tick-period-us 0 equals its run with the 16,667 us throttle (P0: coreinput %d, frames %d, "
           "events %d)%s" % (len((a or {}).get("coreinput", [])), len((a or {}).get("frames", [])),
                             len((a or {}).get("events", [])), "" if diff is None else ": first difference " + diff))
# ---- end of extension D6fS-a ----
# ---- extension D6fS-b (docs/ext-D6fS-b-record.md; the orchestrator's rulings H2, M2, 3 and 4) -----------------------
# The DOS menus in play (the module's docstring): each case's DOS-form run (S3's lines, the chord, the actions from
# F6B_T) and its pair, the DOS run's posted input replayed in Windows form (f6_replay), compared as D6f's pairs.
F6B_T = D6F_T                               # 55,500 ms: in play, no dialog
F6B_END = 57950                             # the replay's end: S3's Space at 58,000 ms is not the case's
F6B_GAME_X = 20                             # a DOS x in GAME's zone (0..59)


def f6b_seq(steps, gap=300, t=F6B_T):
    """keys at t, t + gap, ...: (actions, their times)"""
    acts = []
    times = []
    for k in steps:
        acts += f6_alt(t, k[1:]) if k.startswith("+") else f6_key(t, k)
        times += [t, t + 50, t + 100, t + 150] if k.startswith("+") else [t, t + 50]
        t += gap
    return acts, times


def f6b_cases(game):
    """{name: (actions, the actions' times, decisions included, h2_log1, h2_log2, commands, what)}; game: the GAME
    box's preskin places (f6b-keys's) for the mouse cases, None before"""
    T = F6B_T
    cases = {}
    a, ts = f6b_seq(["+G", "Down", "Down", "Up", "Escape"])
    cases["f6b-keys"] = (a, ts, ["I-play/dead", "I-play/game", "I-menubar/updown", "I-menubar/updown",
                                 "I-menubar/updown", "I-menubar/escape"], [15, 1, 2, 3, 2, 15], [15], [],
                         "Alt+G, Down, Down, Up, Escape: row 0 highlighted at the opening, the keys move it, no command")
    a, ts = f6b_seq(["+G", "Return"])
    a2, ts2 = f6b_seq(["Return"], t=T + 1500)
    cases["f6b-tax"] = (a + a2, ts + ts2, ["I-play/game", "I-menubar/choose"], [15, 1, 15], [15], [102],
                        "Alt+G, Return: Tax Rate chosen through its Windows item (the tax box), Return")
    a, ts = f6b_seq(["+G", "o", "Return", "Down", "Return"])
    a2, ts2 = f6b_seq(["Escape"], t=T + 2200)      # before S3's Space at 58,000 ms (a choice key in the box)
    cases["f6b-options"] = (a + a2, ts + ts2, ["I-play/game", "I-menubar/hotkey", "I-menubar/choose",
                                               "I-menubar/updown", "I-menubar/choose", "I-menubar/escape"],
                            [15, 1, 4, 15], [15, 1, 2, 15], [106],
                            "Alt+G, o, Return, Down, Return, Escape: command 106 and the Options box opened again "
                            "(ruling 4)")
    a, ts = f6b_seq(["+G"] + ["Down"] * 6 + ["Return"], gap=200)
    cases["f6b-gap"] = (a, ts, ["I-play/game", "I-menubar/choose"], [15, 1, 2, 3, 4, 5, 6], [15], [],
                        "Alt+G, Down six times, Return on the blank row: no command, the menu ends")
    if game is not None:
        zone = f6_zone(game, F6B_GAME_X)
        r0 = f6_row(game, "drop_", 0)
        r1 = f6_row(game, "drop_", 1)
        r2 = f6_row(game, "drop_", 2)
        a = (f6_click(T, zone) + [("at", T + 300, "hmouse move %d %d" % r1), ("at", T + 400, "hmouse move %d %d" % r2)] +
             f6_key(T + 800, "Escape"))
        cases["f6b-hover"] = (a, [T, T + 50, T + 300, T + 400, T + 800, T + 850],
                              ["I-menubar/title", "I-menubar/escape"], [15, 0, 15], [15], [],
                              "a click on GAME's zone, moves over rows 1 and 2 without the button, Escape: no highlight")
        a = ([("at", T, "hmouse ldown %d %d" % zone), ("at", T + 200, "hmouse move %d %d" % r0),
              ("at", T + 400, "hmouse move %d %d" % r1), ("at", T + 600, "hmouse lup %d %d" % r1)] +
             f6_key(T + 1500, "Return"))
        cases["f6b-drag"] = (a, [T, T + 200, T + 400, T + 600, T + 1500, T + 1550], ["I-menubar/title"],
                             [15, 0, 1, 2, 15], [15], [103],
                             "a press on GAME's zone, moves held over rows 0 and 1, the release on row 1: command 103")
    return cases


def f6b_digits(cal, k):
    """preskin's h2_logk as its digits (H2_LOG 7 at most), or None"""
    v = cal.get("h2_log%d" % k)
    n = cal.get("h2_n%d" % k)
    if v is None or n is None:
        return None
    return [(v >> (4 * i)) & 15 for i in range(min(n, 7))]


def f6b_menus(tr, t0):
    """events.log's `menu` commands from t0 (ms)"""
    got = []
    for l in (tr or {}).get("events", []):
        w = l.split()
        if len(w) >= 8 and w[0] == "event" and w[6] == "menu" and int(w[3]) >= t0 * 1000:
            got.append(int(w[7], 16))
    return got


def d6fsb_runs(variant, lines, extra, report):
    """extension D6fS-b's cases (f6b_cases): the DOS-form runs and their replayed Windows-form pairs"""
    script_rows = [("at", t, form) for t, form in lines if t < D6F_MS]

    def run_one(job):
        name, rows = job
        path = WORK / ("%s.hostinput" % name)
        d_write(path, rows, name)
        out, rc = execute(variant, name, path, D6F_MS, extra)
        return name, out, rc

    res = {}
    cases = f6b_cases(None)
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res.update({n: (o, rc) for n, o, rc in ex.map(run_one, [(name + "-dos", f6_rows(script_rows, True, c[0]))
                                                                 for name, c in cases.items()])})
    game = {k: v[0] for k, v in preskin(res["f6b-keys-dos"][0]).items() if v}
    ok_game = all(k in game for k in ("bar_l", "bar_t", "drop_ax", "drop_ay", "drop_x", "drop_h", "drop_first"))
    report(ok_game and game.get("drop_rows") in (9, 10),
           "f6b-keys: the GAME drop-down placed (%s rows, at A %s,%s)" % (game.get("drop_rows"), game.get("drop_ax"),
                                                                        game.get("drop_ay")))
    more = {k: v for k, v in f6b_cases(game if ok_game else None).items() if k not in cases}
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res.update({n: (o, rc) for n, o, rc in ex.map(run_one, [(name + "-dos", f6_rows(script_rows, True, c[0]))
                                                                 for name, c in more.items()])})
    cases.update(more)
    wins = []
    for name, c in cases.items():
        tr = trace(res[name + "-dos"][0])
        wins.append((name + "-win", f6_rows(script_rows, False, f6_replay(tr, sorted(set(c[1])), F6B_END))))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res.update({n: (o, rc) for n, o, rc in ex.map(run_one, wins)})
    for name, (_a, _t, want, log1, log2, cmds, what) in cases.items():
        a_out, rc_a = res[name + "-dos"]
        b_out, rc_b = res[name + "-win"]
        a, b = trace(a_out), trace(b_out)
        info = d_info(a_out, a)
        cal = {k: v[0] for k, v in preskin(a_out).items() if v}
        d1, d2 = f6b_digits(cal, 1), f6b_digits(cal, 2)
        got = f6b_menus(a, F6B_T)
        c = end_counts(a_out)
        report(subsequence(info["rows"], want) and d1 == log1 and d2 == log2 and got == cmds and
               c.get("switches", 0) == 1 and rc_a == 0 and (name != "f6b-gap" or cal.get("h2_n1") == 9),
               "%s: %s (decisions %s; DOS highlights %s and %s (h2_n %s, %s); commands %s)" % (
                   name, what, " ".join(r or "-" for r in info["rows"][-8:]), d1, d2, cal.get("h2_n1"),
                   cal.get("h2_n2"), got))
        diff = first_difference(a, b) if a is not None and b is not None else "no trace"
        report(diff is None and rc_a == rc_b,
               "%s equals its Windows-form replay (coreinput %d, frames %d, events %d; exit %d)%s" % (
                   name, len((a or {}).get("coreinput", [])), len((a or {}).get("frames", [])),
                   len((a or {}).get("events", [])), rc_a, "" if diff is None else ": first difference " + diff))
        if name == "f6b-options":
            report(cal.get("reopens") == 1 and cal.get("holds_ended") == 0 and cal.get("reopen") == 0,
                   "f6b-options: one reopening held until the Options popup was open again (reopens %s, holds ended %s, "
                   "pending %s)" % (cal.get("reopens"), cal.get("holds_ended"), cal.get("reopen")))
        if name == "f6b-tax":
            report(cal.get("abox_id", 0) != 0 and cal.get("a_sets", 0) >= 1,
                   "f6b-tax: the tax box shown on the A canvas (box %s, %s sets)" % (cal.get("abox_id"),
                                                                                   cal.get("a_sets")))
# ---- end of extension D6fS-b ----
# ---- extension D6fSc (docs/ext-D6fSc-record.md; the user's report of 2026-10-17 about 18:28 UTC) -------------------
# The named boxes' DOS texts in play (the module's docstring): each box opened at F6C_T in the DOS graphics and closed
# by Escape gives its `preskin` places (its pairing, header lines, rows, DOS width); the quit and revolution questions
# are then clicked on their DOS row 0, below DOS's header lines, and paired with Windows-form runs that click the core's
# item control where the DOS run did and press Return at the release sync.
F6C_T = D6F_T                               # 55,500 ms: in play, no dialog
F6C_CLOSE = F6C_T + 1000                    # the Escape or the click
# {name: (the opening (f6_open's keys), PDOS_R_PAIR_*, header lines, rows (None: any), right - x (None: any), what)}
F6C_CAL = {
    "f6c-quit-cal": (("Q",), 1, 2, 2, 103, "the quit question (Ctrl+Q: command 115's, 1048:0278)"),
    "f6c-retire-cal": (("Retire",), 1, 2, 2, 103, "the Retire question (File > Retire: key 0x171's, 11F0:401A)"),
    # extension D6fSd: the revolution question shows KING.TXT's section REV by its name (pairing 5, the same text)
    "f6c-rev-cal": (("R",), 5, 1, 2, 224, "the revolution question (Ctrl+R)"),
    "f6c-tax-cal": (("T",), 3, 1, None, None, "the tax rate box (Ctrl+T)"),
    "f6c-lux-cal": (("L",), 4, 1, None, None, "the luxuries rate box (Ctrl+L)"),
}
# {name: (its calibration, the opening's keys, what)}
F6C_CLICK = {
    "f6c-quit": ("f6c-quit-cal", ("Q",), "the quit question's DOS row 0 (Keep Playing) clicked: the game goes on"),
    "f6c-rev": ("f6c-rev-cal", ("R",), "the revolution question's DOS row 0 (No thanks.) clicked: no revolution"),
    # extension D6fSd: the tax box at its DOS place (100, 80) (extension D7g2: centred on its Windows window)
    "f6d-tax": ("f6c-tax-cal", ("T",), "the tax box's DOS row 0 at its DOS place clicked: that tax rate"),
}


def d6fsc_runs(variant, lines, extra, report):
    """extension D6fSc: the calibrations' DOS texts, then the two click cases against their Windows-form replays"""
    script_rows = [("at", t, form) for t, form in lines if t < D6F_MS]
    T = F6C_T

    def run_one(job):
        name, rows = job
        path = WORK / ("%s.hostinput" % name)
        d_write(path, rows, name)
        out, rc = execute(variant, name, path, D6F_MS, extra)
        return name, out, rc

    jobs = [(name, f6_rows(script_rows, True, f6_open(T, c[0], True) + f6_key(F6C_CLOSE, "Escape")))
            for name, c in F6C_CAL.items()]
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res = {n: (o, rc) for n, o, rc in ex.map(run_one, jobs)}
    cals = {}
    for name, (_keys, pair, nhdr, nrows, width, what) in F6C_CAL.items():
        out, rc = res[name]
        cal = {k: v[0] for k, v in preskin(out).items() if v}
        cals[name] = cal
        w = cal.get("abox_right", 0) - cal.get("abox_x", 0)
        report(rc == 0 and cal.get("abox_pair") == pair and cal.get("abox_first") == nhdr and
               (cal.get("abox_rows", 0) >= 1 if nrows is None else cal.get("abox_rows") == nrows) and
               (width is None or w == width),
               "%s: %s shows DOS's text (pairing %s, header lines %s, rows %s, DOS width right - x %d)" % (
                   name, what, cal.get("abox_pair"), cal.get("abox_first"), cal.get("abox_rows"), w))
        d6fsd_place(name, out, report)            # extension D6fSd: its section and DOS place
    jobs = []
    acts = {}
    for name, (cname, keys, _what) in F6C_CLICK.items():
        cal = cals[cname]
        if not all(k in cal for k in ("abox_ax", "abox_ay", "abox_x", "abox_h", "abox_first")) or \
                cal.get("abox_h", 0) <= 0:
            report(False, "%s: no places from %s" % (name, cname))
            continue
        acts[name] = f6_open(T, keys, True) + f6_click(F6C_CLOSE, f6_row(cal, "abox_", 0))
        jobs.append((name + "-dos", f6_rows(script_rows, True, acts[name])))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res.update({n: (o, rc) for n, o, rc in ex.map(run_one, jobs)})
    wins = []
    infos = {}
    for name in acts:
        tr = trace(res[name + "-dos"][0])
        info = d_info(res[name + "-dos"][0], tr)
        infos[name] = (info, tr)
        if info["rel"] and info["clicks"]:
            # the release's click on the core's item control at the release, its Return at the release sync
            # (I-menu/release: a pending translation, C.13)
            wins.append((name + "-win", f6_rows(script_rows, False, f6_open(T, F6C_CLICK[name][1]) +
                                                d_click_at(info, F6C_CLOSE + 50) +
                                                d_pair("sync", info["rel"][0], "Return"))))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        res.update({n: (o, rc) for n, o, rc in ex.map(run_one, wins)})
    for name, (cname, _keys, what) in F6C_CLICK.items():
        if name not in acts:
            continue
        info, a = infos[name]
        if name + "-win" not in res:
            report(False, "%s: the DOS-form run produced no click and release sync (decisions %s)" % (
                name, " ".join(r or "-" for r in info["rows"][-4:])))
            continue
        a_out, rc_a = res[name + "-dos"]
        b_out, rc_b = res[name + "-win"]
        b = trace(b_out)
        rows = [r for r in info["rows"] if r is not None and r.startswith("I-menu/")]
        cal = {k: v[0] for k, v in preskin(a_out).items() if v}
        c = end_counts(a_out)
        report(rc_a == 0 and "I-menu/press" in rows and "I-menu/release" in rows and len(info["clicks"]) >= 1 and
               cal.get("abox_pair") == F6C_CAL[cname][1] and cal.get("abox_first") == F6C_CAL[cname][2] and
               c.get("switches", 0) == 1,
               "%s: %s (decisions %s; clicks produced %s; pairing %s, header lines %s)" % (
                   name, what, " ".join(rows) or "-", info["clicks"], cal.get("abox_pair"), cal.get("abox_first")))
        diff = first_difference(a, b) if a is not None and b is not None else "no trace"
        report(diff is None and rc_a == rc_b,
               "%s equals its Windows-form pair (coreinput %d, frames %d, events %d; exit %d)%s" % (
                   name, len((a or {}).get("coreinput", [])), len((a or {}).get("frames", [])),
                   len((a or {}).get("events", [])), rc_a, "" if diff is None else ": first difference " + diff))
# ---- end of extension D6fSc ----
# ---- extension D6fSd (docs/ext-D6fSd-record.md; the brief verify/BRIEF-d6fsd.md) ---------------------------------------
# The A boxes' sections and DOS places (the module's docstring): presentation-diag.log's `preskin2` line for the last
# generic A box, whose abox_id is preskin's.
D6FSD_MAP = (80, 8)                        # the DOS map view's origin (R:1AEA:0008; pdos_reskin.h PDOS_R_MAP_X, _Y)
# {calibration: (section name or None, DOS x, DOS y)}
D6FSD_PLACE = {
    "f6c-quit-cal": (None, 100, 80),        # command 115's (0, 0): its pairing's (100, 80) (R:0403:38C6..38D2)
    "f6c-retire-cal": (None, 100, 80),      # 11F0:401A's (100, 80)
    "f6c-rev-cal": ("REV", 64, 80),         # 11F0:3B85's (64, 80)
    "f6c-tax-cal": (None, 100, 80),         # 11F0:3CFC's
    "f6c-lux-cal": (None, 100, 80),         # 11F0:3E4A's
}


def preskin2(out):
    """presentation-diag.log's `preskin2` line: {name: value}"""
    path = out / "presentation-diag.log"
    line = ""
    if path.is_file():
        line = next((l for l in path.read_text(encoding="utf-8", errors="replace").splitlines()
                     if " preskin2 " in l or l.startswith("preskin2 ")), "")
    w = line.split()
    if "preskin2" not in w:
        return {}
    w = w[w.index("preskin2") + 1:]
    d = {}
    for k in range(0, len(w) - 1, 2):
        try:
            d[w[k]] = int(w[k + 1])
        except ValueError:
            return {}
    return d


def d6fsd_hash(name):
    """a section name's 31-bit FNV-1a hash (pdos_reskin.c src_hash)"""
    h = 2166136261
    for c in name.encode("ascii"):
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h & 0x7FFFFFFF


def d6fsd_place(name, out, report):
    """the last A box of run `name`: its section, the call's DOS place (the diagnostics) and its A place.  Extension
    D7g2 (the user's direction of 2026-10-18 10:57): the box's centre at its Windows window's centre, clamped inside
    the canvas (D6fSd's DOS place mapped from the map window's client origin is no longer the place)"""
    sec, dx, dy = D6FSD_PLACE[name]
    cal = {k: v[0] for k, v in preskin(out).items() if v}
    p2 = preskin2(out)
    mcx, mcy = p2.get("abox_mcx", 0), p2.get("abox_mcy", 0)
    cw, ch = p2.get("abox_cw", 0), p2.get("abox_ch", 0)
    w, h = cal.get("abox_w", 0), cal.get("abox_hh", 0)
    wl, wt, wr, wb = (cal.get("abox_win_" + k, 0) for k in "ltrb")
    ax = max(0, min((wl + wr) // 2 - w // 2, cw - w))
    ay = max(0, min((wt + wb) // 2 - h // 2, ch - h))
    report(p2.get("abox_id") == cal.get("abox_id") and cal.get("abox_id", 0) != 0 and
           p2.get("abox_src") == (d6fsd_hash(sec) if sec else 0) and
           (sec is None or cal.get("abox_pair") == 5) and p2.get("abox_dos") == 1 and p2.get("abox_dx") == dx and
           p2.get("abox_dy") == dy and mcx > 0 and mcy > 0 and w > 0 and h > 0 and cw > 0 and ch > 0 and
           wr > wl and wb > wt and cal.get("abox_ax") == ax and cal.get("abox_ay") == ay,
           "%s: the box %s (the call's DOS place (%d, %d)) centred on its Windows window %d,%d..%d,%d: %d x %d A "
           "pixels at (%s, %s) on the %d x %d canvas, expected (%d, %d) (section %s, pairing %s)" % (
               name, "of section %s" % sec if sec else "without a section", dx, dy, wl, wt, wr, wb, w, h,
               cal.get("abox_ax"), cal.get("abox_ay"), cw, ch, ax, ay, p2.get("abox_src"), cal.get("abox_pair")))


def d6fsd_king(name, out, sec, report):
    """the last MenuZ box of run `name` on either canvas (preskin2's mz_*): KING.TXT's section sec by its name"""
    p2 = preskin2(out)
    report(p2.get("mz_id", 0) != 0 and p2.get("mz_pair") == 5 and p2.get("mz_src") == d6fsd_hash(sec),
           "%s: the last MenuZ box shows KING.TXT's section %s by its name (pairing %s, section hash %s, expected %d)" % (
               name, sec, p2.get("mz_pair"), p2.get("mz_src"), d6fsd_hash(sec)))


# The KING sections a box can show by name (the record's table): the names of preskin2's section hashes
D6FSD_NAMES = ["PMAX", "D1", "D2", "D3", "D4", "D5", "D6", "LEADER", "TAXES", "FAME", "PALACE", "PROVOKE", "RID",
               "ESCHISM", "UMAX", "REV", "SCHISM", "EXCHANGE", "CANCEL", "TRIBUTE", "TAKECIV", "REJECT", "PEACE",
               "GIVECIV", "GIVECASH", "GROVEL", "MOBILIZE", "ATTITUDE", "GIVEMORE", "NOCONTACT", "ATWAR", "MERCENARY",
               "UNFORTUNATE", "TREATY", "HELPME", "CRUSADE", "GAPE", "THREAT", "THREAT1", "THREAT2"]


# D7k's audience (d7k-leader-cal, -dos): the boxes that show a KING text by its name, in their order: the treaty offer
# (PEACE, Reject and Accept), the welcome speech (TREATY), then "You respond" (THREAT with the core's two answers
# appended, 1160:197E..1A25: the fallback, D7k's text); the greeting is not a KING text
D6FSD_LEADER_PAIRED = ["PEACE", "TREATY"]
D6FSD_LEADER_UNPAIRED = ["THREAT"]


def d6fsd_names(hashes):
    by = {d6fsd_hash(n): n for n in D6FSD_NAMES}
    return [by.get(h, "#%d" % h) for h in hashes]


def d6fsd_sections(name, out, paired, unpaired, report):
    """run `name`'s MenuZ calls that ended with a box showing a section the core loaded by name (preskin2's mz_sect,
    mz_s0..9 in their order; mz_fall, mz_f0..3): the paired sections and the unpaired ones (D7k's text) as expected,
    every byte of the paired texts drawn in the box's font (mz_miss 0: the leader font in an audience)"""
    p2 = preskin2(out)
    got = [p2.get("mz_s%d" % k, 0) for k in range(min(p2.get("mz_sect", 0), 10))]
    fall = [p2.get("mz_f%d" % k, 0) for k in range(min(p2.get("mz_fall", 0), 4))]
    report(p2.get("mz_sect") == len(paired) and got == [d6fsd_hash(n) for n in paired][:10] and
           p2.get("mz_fall") == len(unpaired) and fall == [d6fsd_hash(n) for n in unpaired][:4] and
           p2.get("mz_miss") == 0,
           "%s: the boxes showing a KING text by its name: paired %s (expected %s), unpaired %s (expected %s), bytes "
           "without a glyph in the box's font %s" % (
               name, d6fsd_names(got) or "none", paired or "none", d6fsd_names(fall) or "none", unpaired or "none",
               p2.get("mz_miss")))
# ---- end of extension D6fSd ----
# ---- extension D7a (docs/verify/BRIEF-d7.md unit D7a; C.12.7 I-report; pdos_scn_report.h) ---------------------------
# Advisors > City Status in play (S3's lines to its Space at 58,000 ms, the DOS profile from D6D_SWITCH_MS): Ctrl+1 (the
# core's accelerator; passed on the A canvas) at D7A_T opens it, and at D7A_CLOSE, in the report's wait
# (CloseReportScreen's WaitForKeyOrClick), the DOS form presses far from the report window's centre: class X passes the
# press at its I5 point (the core takes a click wherever it is: the position is irrelevant); the Windows form clicks at
# the point the DOS run gave the core, with no profile switch.
D7A_MS = 60000
D7A_T = 55500                               # in play, no dialog (S3's Return at 55,000 ms closed the last one)
D7A_CLOSE = D7A_T + 1500
D7A_POINT = (20, 190)                       # an N point near the canvas's lower left corner
D7A_OPEN = [("at", D7A_T, "hkey down 11 1D ctrl"), ("at", D7A_T + 50, "hkey down 31 02 ctrl"),
            ("at", D7A_T + 100, "hkey up 31 02"), ("at", D7A_T + 150, "hkey up 11 1D")]
D7A_SEQ_INTRO = 1                           # pdos_tl.h PDOS_SEQ_INTRO: the report's steps (no timeline of their own)
D7A_SEQ_FADE = 3                            # PDOS_SEQ_FX_FADE: the return's steps (C.9)


def d7a_steps(out):
    """timeline.log's steps: [(seq, op, us, dos, arg)]"""
    path = out / "timeline.log"
    got = []
    for l in path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []:
        w = l.split()
        if len(w) >= 11 and w[0] == "step" and w[3] == "frame" and w[5] == "us" and w[7] == "dos":
            got.append((int(w[1]), w[2], int(w[6]), w[8], int(w[10])))
    return got


def d7a_shows(out):
    """presented.log's shows of the DOS profile: [(us, w, h)]"""
    path = out / "presented.log"
    got = []
    for l in path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []:
        w = l.split()
        if len(w) >= 11 and w[0] == "presented" and w[3] == "virtual_us" and w[5] == "profile" and w[6] == "dos":
            got.append((int(w[4]), int(w[8]), int(w[10])))
    return got


def d7a_runs(variant, lines, extra, report):
    """extension D7a: the O14 report's close (I-report/press) against its Windows form; the report's steps, the return
    trigger and the N frame in the DOS-form run"""
    script_rows = [("at", t, form) for t, form in lines if t < D7A_MS]
    opts = extra + ["--presented", "1"]
    path = WORK / "d7a-report-dos.hostinput"
    d_write(path, script_rows + d_chord(D6D_SWITCH_MS) + D7A_OPEN + d_press(D7A_CLOSE, *D7A_POINT),
            "d7a-report: City Status in the DOS profile, closed by a press far from the window's centre")
    dos_out, rc_dos = execute(variant, "d7a-report-dos", path, D7A_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and r.startswith("I-report/")]
    e = info["end"]
    report(rows == ["I-report/press"] and len(info["clicks"]) == 1 and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7a-report: the DOS-form press decided by %s, %d click produced at %s (class X)" % (
               " ".join(rows) or "(no I-report row)", len(info["clicks"]), info["clicks"]))
    win_path = WORK / "d7a-report-win.hostinput"
    win_rows = script_rows + D7A_OPEN + (d_press_win(info, D7A_CLOSE) if info["clicks"] else [])
    d_write(win_path, win_rows, "d7a-report: City Status in the Windows profile, the click where the DOS run gave it")
    win_out, rc_win = execute(variant, "d7a-report-win", win_path, D7A_MS, opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7a-report equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    st = d7a_steps(dos_out)
    rep = [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == "report"]
    cps = [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == "report_copy"]
    end = [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == "report_end"]
    # extension D7d: S3's city screen (52,183 .. 55,002 ms) is an N scene with its own return before the report's
    ret = [x for x in st if x[0] == D7A_SEQ_FADE and x[1] == "return" and rep and x[2] >= rep[0][2]]
    fades = [x for x in st if x[0] == D7A_SEQ_FADE and x[1] in ("return_fade_end", "return_fade_abandon")]
    ok = len(rep) == 1 and rep[0][3] == "O14:186F" and rep[0][4] == 67 and \
        D7A_T * 1000 <= rep[0][2] < D7A_CLOSE * 1000 and \
        len(cps) >= 1 and all(rep[0][2] <= c[2] <= end[0][2] for c in cps if end) and \
        len(end) == 1 and end[0][3] == "O14:013B" and end[0][4] == 0 and end[0][2] >= D7A_CLOSE * 1000 and \
        len(ret) == 1 and ret[0][3] == "R:0866:25D7" and ret[0][4] == 0 and ret[0][2] >= end[0][2] and not fades
    report(ok, "d7a-report: timeline.log report (O14:186F, row 67) at %s us, %d copies, report_end (exit kind 0) at "
           "%s us, the return trigger kind 0 at %s us, no fade (O14:013B restores the screen)" % (
               rep[0][2] if rep else "-", len(cps), end[0][2] if end else "-", ret[0][2] if ret else "-"))
    shows = d7a_shows(dos_out)
    during = [s for s in shows if rep and end and rep[0][2] <= s[0] < end[0][2]]
    after = [s for s in shows if end and s[0] > end[0][2]]
    report(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(after) > 0 and
           all((w, h) != (320, 200) for _u, w, h in after),
           "d7a-report: the DOS profile shows the 320x200 N frame while the report is open (%d shows), the A frame "
           "after it (%d shows)" % (len(during), len(after)))
    dr = diag_line(dos_out, "report")
    city_ends = diag_line(dos_out, "city").get("ends", 0)    # extension D7d: the city screen's return (kind none)
    report(dr.get("opens") == 1 and dr.get("ends") == 1 and dr.get("titles", 0) >= 1 and dr.get("copies", 0) >= 1 and
           dr.get("return_none") == 1 + city_ends and dr.get("return_1b44") == 0 and dr.get("return_1beb") == 0 and
           dr.get("fade_abandoned") == 0,
           "d7a-report: presentation-diag `report` %s" % " ".join("%s %d" % kv for kv in sorted(dr.items())))
# ---- end of extension D7a ----
# ---- extension D7b (docs/verify/BRIEF-d7.md unit D7b; C.14.2 class P; pdos_scn_report.h pdos_report_info_wait) ------
# Advisors > Intelligence in play (S3's lines, the DOS profile from D6D_SWITCH_MS): Ctrl+3 at D7B_T opens it; in its
# wait for INFO (PollMouseClick at ShowIntelligenceAdvisor's poll) the DOS form presses at D7B_POINT: class P posts the
# click at the client's origin + ceil(16L / 10), which PollMouseClick's (d * 10) / 16 gives back as the DOS point (the
# 7.8 pair: a DOS-point click against the Windows device click); the core then closes the list (no dossier at this
# point of S3) and waits in CloseReportScreen, where a press anywhere (class X) ends it.  The Windows form clicks at the
# device points the DOS run gave the core, with no profile switch.
D7B_MS = 60000
D7B_T = 55500
D7B_INFO = D7B_T + 1200
D7B_CLOSE = D7B_INFO + 700                   # before S3's Space at 58,000 ms (on the map then)
D7B_POINT = (300, 52)                       # x > 0x119, row (52 - 0x1C) / 0x18 = 1 (O14:10B8..10CA)
D7B_OPEN = [("at", D7B_T, "hkey down 11 1D ctrl"), ("at", D7B_T + 50, "hkey down 33 04 ctrl"),
            ("at", D7B_T + 100, "hkey up 33 04"), ("at", D7B_T + 150, "hkey up 11 1D")]


def d7b_ceil16(l):
    """class P's device coordinate (pdos_mouse_ceil16): ceil(16 L / 10)"""
    return (16 * l + 9) // 10


def d7b_runs(variant, lines, extra, report):
    """extension D7b: Intelligence's INFO press (I-report/info-press, class P) and the close against their Windows
    form; the report's steps and diag line in the DOS-form run"""
    script_rows = [("at", t, form) for t, form in lines if t < D7B_MS]
    opts = extra + ["--presented", "1"]
    path = WORK / "d7b-info-dos.hostinput"
    d_write(path, script_rows + d_chord(D6D_SWITCH_MS) + D7B_OPEN + d_press(D7B_INFO, *D7B_POINT) +
            d_press(D7B_CLOSE, *D7A_POINT),
            "d7b-info: Intelligence in the DOS profile, a press on row 1's INFO column, then a press anywhere")
    dos_out, rc_dos = execute(variant, "d7b-info-dos", path, D7B_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and r.startswith("I-report/")]
    e = info["end"]
    cl = info["clicks"]
    lups = [(int(w[10]), int(w[12])) for w in (l.split() for l in (a or {}).get("coreinput", []))
            if len(w) >= 13 and w[4] == "0202"]
    want = None
    if len(cl) == 2:
        ox, oy = cl[1][0] - 256, cl[1][1] - 160          # the class-X click: the 512 x 320 client's centre
        want = (ox + d7b_ceil16(D7B_POINT[0]), oy + d7b_ceil16(D7B_POINT[1]))
    report(rows == ["I-report/info-press", "I-report/press"] and len(cl) == 2 and cl[0] == want and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7b-info: the DOS-form presses decided by %s, clicks at %s (class P: the client's origin + ceil(16L/10) "
           "of %s = %s; then class X)" % (" ".join(rows) or "(no I-report row)", cl, D7B_POINT, want))
    win_rows = list(script_rows) + D7B_OPEN
    for k, t in enumerate((D7B_INFO, D7B_CLOSE)):
        if k < len(cl):
            x, y = cl[k]
            rx, ry = lups[k] if k < len(lups) else (x, y)
            win_rows += [("at", t, "hmouse move %d %d" % (x, y)), ("at", t, "hmouse ldown %d %d" % (x, y)),
                         ("at", t + 100, "hmouse lup %d %d" % (rx, ry))]
    win_path = WORK / "d7b-info-win.hostinput"
    d_write(win_path, win_rows, "d7b-info: Intelligence in the Windows profile, the clicks where the DOS run gave them")
    win_out, rc_win = execute(variant, "d7b-info-win", win_path, D7B_MS, opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7b-info equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    st = d7a_steps(dos_out)
    rep = [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == "report"]
    end = [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == "report_end"]
    ok = len(rep) == 1 and rep[0][3] == "O14:0D43" and rep[0][4] == 69 and D7B_T * 1000 <= rep[0][2] < D7B_INFO * 1000 \
        and len(end) == 1 and end[0][4] == 0 and end[0][2] >= D7B_CLOSE * 1000
    report(ok, "d7b-info: timeline.log report (O14:0D43, row 69) at %s us, report_end (exit kind 0) at %s us" % (
        rep[0][2] if rep else "-", end[0][2] if end else "-"))
    dr = diag_line(dos_out, "report")
    city_ends = diag_line(dos_out, "city").get("ends", 0)    # extension D7d: the city screen's return (kind none)
    report(dr.get("opens") == 1 and dr.get("ends") == 1 and dr.get("info_waits") == 1 and dr.get("nests") == 0 and
           dr.get("return_none") == 1 + city_ends,
           "d7b-info: presentation-diag `report` %s" % " ".join("%s %d" % kv for kv in sorted(dr.items())))
# ---- end of extension D7b ----
# ---- extension D7c (docs/verify/BRIEF-d7.md unit D7c; C.12.7 I-report; pdos_scn_report.h, pdos_scn_world.h) ---------
# World > World Map in play (S3's lines, the DOS profile from D6D_SWITCH_MS), reached as it is reachable now: F10 on
# the A canvas (I-play/fkey: Ctrl+0 produced at the key's press, the core's accelerator for command 504; D6fSb's DOS
# WORLD menu comes later); the Windows form presses Ctrl+0 at the same time, with no profile switch.  In the map's key
# wait (CloseReportScreen's WaitForKeyOrClick) the DOS form presses at D7A_POINT (I-report/press, class X); the
# Windows form clicks where the DOS run gave the core.
D7C_MS = 60000
D7C_T = 55500
D7C_CLOSE = D7C_T + 1500                    # before S3's Space at 58,000 ms
D7C_F10 = [("at", D7C_T, "hkey down 79 44"), ("at", D7C_T + 50, "hkey up 79 44")]
D7C_CTRL0 = [("at", D7C_T, "hkey down 11 1D ctrl"), ("at", D7C_T, "hkey down 30 0B ctrl"),
             ("at", D7C_T, "hkey up 30 0B"), ("at", D7C_T, "hkey up 11 1D")]


def d7c_runs(variant, lines, extra, report):
    """extension D7c: the World Map (F10 <-> Ctrl+0) closed by a press (I-report/press) against its Windows form; the
    report's steps, the DOS map's step, the return trigger and the N frame in the DOS-form run"""
    script_rows = [("at", t, form) for t, form in lines if t < D7C_MS]
    opts = extra + ["--presented", "1"]
    path = WORK / "d7c-world-dos.hostinput"
    d_write(path, script_rows + d_chord(D6D_SWITCH_MS) + D7C_F10 + d_press(D7C_CLOSE, *D7A_POINT),
            "d7c-world: the World Map by F10 in the DOS profile, closed by a press far from the window's centre")
    dos_out, rc_dos = execute(variant, "d7c-world-dos", path, D7C_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and (r.startswith("I-report/") or r == "I-play/fkey")]
    e = info["end"]
    report(rows == ["I-play/fkey", "I-report/press"] and len(info["clicks"]) == 1 and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7c-world: F10 decided by I-play/fkey, the press by I-report/press (%s), %d click produced at %s "
           "(class X)" % (" ".join(rows) or "(no row)", len(info["clicks"]), info["clicks"]))
    win_path = WORK / "d7c-world-win.hostinput"
    win_rows = script_rows + D7C_CTRL0 + (d_press_win(info, D7C_CLOSE) if info["clicks"] else [])
    d_write(win_path, win_rows, "d7c-world: the World Map by Ctrl+0 in the Windows profile, the click where the DOS "
            "run gave it")
    win_out, rc_win = execute(variant, "d7c-world-win", win_path, D7C_MS, opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7c-world equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    st = d7a_steps(dos_out)
    rep = [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == "report"]
    wm = [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == "report_world"]
    end = [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == "report_end"]
    # extension D7d: S3's city screen (an N scene) returns with the kind none at 55,002 ms, before the map
    ret = [x for x in st if x[0] == D7A_SEQ_FADE and x[1] == "return" and rep and x[2] >= rep[0][2]]
    fades = [x for x in st if x[0] == D7A_SEQ_FADE and x[1] in ("return_fade_end", "return_fade_abandon")]
    ok = len(rep) == 1 and rep[0][3] == "O12:0000" and rep[0][4] == 76 and \
        D7C_T * 1000 <= rep[0][2] < D7C_CLOSE * 1000 and \
        len(wm) == 1 and wm[0][3] == "O12:0000" and wm[0][4] > 0 and rep[0][2] <= wm[0][2] < D7C_CLOSE * 1000 and \
        len(end) == 1 and end[0][4] == 0 and end[0][2] >= D7C_CLOSE * 1000 and \
        len(ret) == 1 and ret[0][4] == 0 and ret[0][2] >= end[0][2] and not fades
    report(ok, "d7c-world: timeline.log report (O12:0000, row 76) at %s us, report_world (%s squares) at %s us, "
           "report_end (exit kind 0) at %s us, the return trigger kind 0 at %s us, no fade" % (
               rep[0][2] if rep else "-", wm[0][4] if wm else "-", wm[0][2] if wm else "-",
               end[0][2] if end else "-", ret[0][2] if ret else "-"))
    shows = d7a_shows(dos_out)
    during = [s for s in shows if rep and end and rep[0][2] <= s[0] < end[0][2]]
    after = [s for s in shows if end and s[0] > end[0][2]]
    report(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(after) > 0 and
           all((w, h) != (320, 200) for _u, w, h in after),
           "d7c-world: the DOS profile shows the 320x200 N frame while the map is open (%d shows), the A frame after "
           "it (%d shows)" % (len(during), len(after)))
    dr = diag_line(dos_out, "report")
    city_ends = diag_line(dos_out, "city").get("ends", 0)    # extension D7d: the city screen's return (kind none)
    report(dr.get("opens") == 1 and dr.get("ends") == 1 and dr.get("world_maps") == 1 and
           dr.get("world_squares", 0) > 0 and dr.get("world_unread") == 0 and dr.get("copies") == 0 and
           dr.get("other") == 0 and dr.get("tile_unknown") == 0 and dr.get("return_none") == 1 + city_ends,
           "d7c-world: presentation-diag `report` %s" % " ".join("%s %d" % kv for kv in sorted(dr.items())))
# ---- end of extension D7c ----
# ---- extension D7d (C.12.7 I-city; the DOS city screen, pdos_scn_city.h) ------------------------------------------
# S3 founds Rome at 42,000 ms; the core's city screen (ProcessCity, dialog 148) runs from 52,183 ms to S3's Return at
# 55,000 ms, which leaves it.  With the DOS profile from D6D_SWITCH_MS it is the DOS city screen: a press on a corner
# square of the 5x5 map (outside the city's radius: DOS only redisplays, the core's '#'), h, a press on the map square
# east of the city and one on the INFO tab, then S3's Return (both city screens leave on it: passed with its own
# release).  The Windows form: the characters and the click the DOS run gave the core (a character message alone:
# a key down H would be the accelerator of command 312), at the user's action's time, with no profile switch.
D7D_MS = 56500
D7D_CORNER = 52700
D7D_H = 53300
D7D_MAP = 53900
D7D_TAB = 54500
D7D_RETURN = 55000                          # S3's Return
D7D_CORNER_POINT = (136, 32)                # R:0D12:5A60: dx -2, dy -2: no radius index
D7D_MAP_POINT = (184, 64)                   # R:0D12:5A60: x >> 4 = 11 (dx 1), (y - 24) >> 4 = 2 (dy 0)
D7D_TAB_POINT = (104, 110)                  # R:0D12:4BBA: y in 6Ah..74h, (x - 60h) / 32 = 0 (INFO: i)
D7D_DOS_KEYS = [("at", D7D_H, "hkey down 48 23 ch 68"), ("at", D7D_H + 50, "hkey up 48 23")]
D7D_WIN_KEYS = [("at", D7D_CORNER, "hchar 23"), ("at", D7D_H, "hchar 68"), ("at", D7D_TAB, "hchar 69")]
D7D_ROWS = ["I-city/press", "I-city/key", "I-city/press", "I-city/press", "I-city/key"]


def d7d_runs(variant, lines, extra, report):
    """extension D7d: the DOS city screen's keys and presses (I-city) against their Windows form; its steps, frame and
    self-check in the DOS-form run"""
    script_rows = [("at", t, form) for t, form in lines if t < D7D_MS]
    opts = extra + ["--presented", "1"]
    path = WORK / "d7d-city-dos.hostinput"
    d_write(path, script_rows + d_chord(D6D_SWITCH_MS) + d_press(D7D_CORNER, *D7D_CORNER_POINT) + D7D_DOS_KEYS +
            d_press(D7D_MAP, *D7D_MAP_POINT) + d_press(D7D_TAB, *D7D_TAB_POINT),
            "d7d-city: Rome's city screen in the DOS profile: a corner square, h, a map square, the INFO tab, S3's "
            "Return")
    dos_out, rc_dos = execute(variant, "d7d-city-dos", path, D7D_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and r.startswith("I-city/")]
    e = info["end"]
    cl = info["clicks"]
    ret_up = [w for w in (l.split() for l in (a or {}).get("coreinput", []))
              if len(w) >= 8 and w[4] == "0101" and w[6] == "000D" and int(w[2]) >= D7D_RETURN * 1000]
    report(rows == D7D_ROWS and len(cl) == 1 and len(ret_up) >= 1 and int(ret_up[0][2]) >= (D7D_RETURN + 50) * 1000 and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7d-city: the DOS-form actions decided by %s, %d click produced at %s, Return's release at its own time "
           "(%s us)" % (" ".join(rows) or "(no I-city row)", len(cl), cl, ret_up[0][2] if ret_up else "-"))
    win_rows = list(script_rows) + D7D_WIN_KEYS + (win_click(D7D_MAP, *cl[0]) if cl else [])
    win_path = WORK / "d7d-city-win.hostinput"
    d_write(win_path, win_rows, "d7d-city: Rome's city screen in the Windows profile: the DOS run's keys and click")
    win_out, rc_win = execute(variant, "d7d-city-win", win_path, D7D_MS, opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7d-city equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    st = d7a_steps(dos_out)
    beg = [x for x in st if x[1] == "city"]
    end = [x for x in st if x[1] == "city_end"]
    ok = len(beg) == 1 and beg[0][3] == "R:0D12:0045" and beg[0][2] < D7D_CORNER * 1000 and \
        len(end) == 1 and end[0][3] == "R:0D12:5CC2" and end[0][2] >= D7D_RETURN * 1000
    report(ok, "d7d-city: timeline.log city (R:0D12:0045) at %s us, city_end (R:0D12:5CC2) at %s us" % (
        beg[0][2] if beg else "-", end[0][2] if end else "-"))
    shows = d7a_shows(dos_out)
    during = [s for s in shows if beg and end and beg[0][2] < s[0] < end[0][2]]
    report(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during),
           "d7d-city: the DOS profile shows the 320x200 N frame while the city screen is open (%d shows)" % len(during))
    dc = diag_line(dos_out, "city")
    report(dc.get("sessions") == 1 and dc.get("ends") == 1 and dc.get("keys") == 2 and dc.get("presses") == 3 and
           dc.get("renders", 0) >= 5 and dc.get("checks") == dc.get("renders") and
           all(dc.get(k) == 0 for k in ("mismatch_food", "mismatch_shields", "mismatch_trade", "mismatch_happy",
                                        "mismatch_unhappy", "no_state", "stale", "refused")),
           "d7d-city: presentation-diag `city` %s" % " ".join("%s %d" % kv for kv in sorted(dc.items())))
# ---- end of extension D7d ----


# ---- extension D7e (docs/verify/BRIEF-d7.md unit D7e; C.12.7 I-wait; pdos_scn_cityview.h) ----------------------------
# S3 founds Rome at 42,000 ms; its Return at 48,000 ms leads to the core's founding scene (ShowCityFoundedAnimation
# 11B8:14E5, row 109) from 48,002 ms.  With the DOS profile from D6D_SWITCH_MS it is the DOS founding scene (O22:0EAF):
#   d7e-found: S3's Return at 52,000 ms (I-wait/key, passed: the core's Button() takes it) cuts it short; the core shows
#              no view (a key was pending), the founding ends with R:0238:1BEB's kind and the city screen follows at
#              once (52,183 ms), so no A frame and no return between them (the city screen's own end names the return);
#   d7e-view:  without S3's keys from 52,000 ms the founding's 40 steps run to 55,971 ms, the fade to black (60
#              frames), then the city view (-3) drawn after it with the HILL.PAL fade-in (90 frames) and the cycling;
#              a Return at D7E_VIEW_KEY ends the view (I-wait/key, passed: the core's WaitForKeyOrClick), then the
#              founding, and the city screen follows;
#   d7e-city:  on the DOS city screen after d7e-found's founding, v (I-city/key: the core's 'v') shows the city view
#              (-1) over it at once, a Return (I-wait/key) ends the view back to the city screen (the play palette at
#              once, no exit kind of the view's), S3's Return at 55,000 ms closes the city screen.
# The Windows forms are the same lines without the chord (d7e-city: v as its character message, as d7d's pair).
D7E_FOUND_MS = 53000
D7E_START = 48000                           # S3's Return before the founding scene
D7E_CUT = 52000                             # S3's Return in the founding scene
D7E_VIEW_MS = 61000
D7E_VIEW_KEY = 60000                        # after the view's fade-in and the cycling's start (about 58,111 ms)
D7E_SEQ_FADE = 3                            # PDOS_SEQ_FX_FADE: the scenes' TX steps and the return's
D7E_FOUND_FADE = 60                         # R:0000:04D4(10): 10 steps of 6 frames (O22:10FC)
D7E_FADE_IN = 90                            # R:0000:04AA(15): 15 steps of 6 frames (O19:0EB9)
D7E_CITY_MS = 56000
D7E_CITY_V = 53000                          # on the city screen (52,183 .. 55,002 ms)
D7E_CITY_RETURN = 54000                     # in the view
D7E_CITY_CLOSE = 55000                      # S3's Return on the city screen


def d7e_pair(variant, name, dos_rows, win_rows, ms, opts, title, report, want=("I-wait/key",)):
    """one DOS-form run and its Windows form: the DOS run's output; the I-wait and I-city rows and the equality
    reported"""
    path = WORK / ("%s-dos.hostinput" % name)
    d_write(path, dos_rows, "%s: %s in the DOS profile" % (name, title))
    dos_out, rc_dos = execute(variant, name + "-dos", path, ms, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and (r.startswith("I-wait/") or r.startswith("I-city/"))]
    e = info["end"]
    # extension D7g2: S3's Return at 48 s closes the instant advice note (dialog 135) before the founding scene:
    # I-wait/note-return (passed as typed)
    report(rows == ["I-wait/note-return"] + list(want) and len(info["clicks"]) == 0 and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "%s: the keys decided by %s (passed), %d clicks produced" % (
               name, " ".join(rows) or "(no I-wait row)", len(info["clicks"])))
    win_path = WORK / ("%s-win.hostinput" % name)
    d_write(win_path, win_rows, "%s: %s in the Windows profile" % (name, title))
    win_out, rc_win = execute(variant, name + "-win", win_path, ms, opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "%s equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               name, len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    return dos_out


def d7e_n_shows(name, out, t0, report):
    """after the founding's start to the run's end the DOS profile's last show at every instant is the 320x200 N
    frame: the founding, the view and the city screen follow each other without an A frame between (at the instant
    the founding ends and the city screen begins, the core's same instant, an A-frame show precedes the city screen's
    first show; deviation in the record)"""
    shows = [x for x in d7a_shows(out) if t0 is not None and x[0] > t0]
    last = {}
    for u, w, h in shows:
        last[u] = (w, h)
    a_inst = [u for u, w, h in shows if (w, h) != (320, 200)]
    report(len(shows) > 0 and all(wh == (320, 200) for wh in last.values()) and len(a_inst) <= 1,
           "%s: the DOS profile shows the 320x200 N frame from the founding's start to the run's end (%d shows, %d "
           "instants; an A-frame show superseded at its instant: %s)" % (name, len(shows), len(last),
                                                                        a_inst or "none"))


def d7e_runs(variant, lines, extra, report):
    """extension D7e: the DOS founding scene cut short and the city view after it (I-wait/key) against their Windows
    forms; the scenes' steps, the exit kinds, the N frame and the diag line in the DOS-form runs"""
    opts = extra + ["--presented", "1"]
    # d7e-found: S3's Return cuts the founding short
    rows = [("at", t, form) for t, form in lines if t < D7E_FOUND_MS]
    out = d7e_pair(variant, "d7e-found", rows + d_chord(D6D_SWITCH_MS), rows, D7E_FOUND_MS, opts,
                   "Rome's founding scene cut short by S3's Return", report)    # the city screen's Return not yet
    st = d7a_steps(out)

    def one(seq, op):
        got = [x for x in st if x[0] == seq and x[1] == op]
        return got[0] if len(got) == 1 else None
    fd, ff, fend, city = one(1, "found"), one(D7E_SEQ_FADE, "found_fade"), one(1, "found_end"), one(1, "city")
    views = [x for x in st if x[1] == "cityview"]
    rets = [x for x in st if x[0] == D7E_SEQ_FADE and x[1] == "return" and fend and x[2] >= fend[2]]
    ok = (None not in (fd, ff, fend, city) and fd[3] == "O22:0EAF" and D7E_START * 1000 < fd[2] < D7E_CUT * 1000 and
          ff[3] == "O22:10FC" and ff[4] == 10 and ff[2] >= D7E_CUT * 1000 and fend[3] == "O22:113E" and
          fend[4] == 2 and ff[2] <= fend[2] and city[2] == fend[2] and not views and not rets)
    report(ok, "d7e-found: timeline.log found (O22:0EAF) at %s us, found_fade (O22:10FC) at the window's close at %s "
           "us, found_end (no view: exit kind %s, O22:113E) at %s us, the city screen at %s us, no return between "
           "(%d)" % (fd[2] if fd else "-", ff[2] if ff else "-", fend[4] if fend else "-", fend[2] if fend else "-",
                     city[2] if city else "-", len(rets)))
    d7e_n_shows("d7e-found", out, fd[2] if fd else None, report)
    dc = diag_line(out, "cityview")
    report(dc.get("founds") == 1 and dc.get("found_steps", 0) >= 1 and dc.get("ends") == 1 and dc.get("views") == 0 and
           dc.get("renders") == 0 and dc.get("texts") == 1 and dc.get("fades") == 1 and dc.get("back_to_city") == 0 and
           dc.get("pic_missing") == 0 and dc.get("unread") == 0 and dc.get("absorbed", 0) >= 1,
           "d7e-found: presentation-diag `cityview` %s" % " ".join("%s %d" % kv for kv in sorted(dc.items())))
    # d7e-view: the founding to its end, the view (-3) after its fade, a Return
    if D7_REPRESENTATIVE:
        return                       # extension D7o (decision 13): d7e-found represents D7e's family
    rows = [("at", t, form) for t, form in lines if t < D7E_CUT] + d_key(D7E_VIEW_KEY, "Return")
    out = d7e_pair(variant, "d7e-view", rows + d_chord(D6D_SWITCH_MS), rows, D7E_VIEW_MS, opts,
                   "Rome's founding scene and the city view after it, a Return", report)
    st = d7a_steps(out)
    fd, ff, fend, city = one(1, "found"), one(D7E_SEQ_FADE, "found_fade"), one(1, "found_end"), one(1, "city")
    cv, draw, fin = one(1, "cityview"), one(D7E_SEQ_FADE, "cityview_draw"), one(D7E_SEQ_FADE, "cityview_fade_in")
    cyc, cend = one(D7E_SEQ_FADE, "cityview_cycle"), one(1, "cityview_end")
    ok = (None not in (fd, ff, fend, city, cv, draw, fin, cyc, cend) and fd[3] == "O22:0EAF" and
          ff[2] < D7E_VIEW_KEY * 1000 and cv[3] == "O19:0000" and cv[4] == -3 and ff[2] <= cv[2] and
          draw[3] == "O19:0E47" and draw[2] == ff[2] + d7j_frame_us(D7E_FOUND_FADE) and fin[3] == "O19:0EB9" and
          fin[4] == 15 and fin[2] == draw[2] and cyc[4] == 4 and cyc[2] == draw[2] + d7j_frame_us(D7E_FADE_IN) and
          cyc[2] < D7E_VIEW_KEY * 1000 and cend[3] == "O19:0FCF" and cend[4] == 2 and
          cend[2] >= D7E_VIEW_KEY * 1000 and fend[3] == "O22:1143" and fend[4] == 0 and fend[2] >= cend[2] and
          city[2] == fend[2])
    report(ok, "d7e-view: timeline.log found at %s us, found_fade at %s us, cityview (-3, O19:0000) at %s us, drawn "
           "60 frames after the fade's start (%s us) with the HILL.PAL fade-in (O19:0EB9), the cycling slot 4 90 "
           "frames later (%s us), cityview_end (exit kind %s, O19:0FCF) at %s us, found_end (kind %s, O22:1143), the "
           "city screen at %s us" % (fd[2] if fd else "-", ff[2] if ff else "-", cv[2] if cv else "-",
                                     draw[2] if draw else "-", cyc[2] if cyc else "-", cend[4] if cend else "-",
                                     cend[2] if cend else "-", fend[4] if fend else "-", city[2] if city else "-"))
    d7e_n_shows("d7e-view", out, fd[2] if fd else None, report)
    dc = diag_line(out, "cityview")
    report(dc.get("founds") == 1 and dc.get("found_steps") == 40 and dc.get("views") == 1 and dc.get("renders") == 1 and
           dc.get("houses", 0) >= 1 and dc.get("cell_bad") == 0 and dc.get("citizens") == 0 and dc.get("texts") == 3 and
           dc.get("fades") == 2 and dc.get("ends") == 2 and dc.get("back_to_city") == 0 and
           dc.get("pic_missing") == 0 and dc.get("unread") == 0,
           "d7e-view: presentation-diag `cityview` %s" % " ".join("%s %d" % kv for kv in sorted(dc.items())))
    # d7e-city: the view from the DOS city screen and back
    rows = [("at", t, form) for t, form in lines if t < D7E_CITY_MS] + d_key(D7E_CITY_RETURN, "Return")
    out = d7e_pair(variant, "d7e-city", rows + d_chord(D6D_SWITCH_MS) + d_key(D7E_CITY_V, "v"),
                   rows + [("at", D7E_CITY_V, "hchar 76")], D7E_CITY_MS, opts,
                   "Rome's city view from its city screen (v), a Return, S3's Return", report,
                   ("I-wait/key", "I-city/key", "I-wait/key", "I-city/key"))
    st = d7a_steps(out)
    cv, draw, cyc = one(1, "cityview"), one(D7E_SEQ_FADE, "cityview_draw"), one(D7E_SEQ_FADE, "cityview_cycle")
    cend = one(1, "cityview_end")
    city, cityend = one(1, "city"), one(1, "city_end")
    redraw = [x for x in st if x[1] == "city_draw" and cend and x[2] >= cend[2]]
    fins = [x for x in st if x[1] == "cityview_fade_in"]
    rets = [x for x in st if x[0] == D7E_SEQ_FADE and x[1] == "return" and cend and x[2] > cend[2]]
    ok = (None not in (cv, draw, cyc, cend, city, cityend) and cv[3] == "O19:0000" and cv[4] == -1 and
          D7E_CITY_V * 1000 <= cv[2] < D7E_CITY_RETURN * 1000 and draw[2] == cv[2] and cyc[2] == cv[2] and
          cyc[4] == 4 and not fins and cend[3] == "O19:0FCF" and cend[4] == 2 and
          D7E_CITY_RETURN * 1000 <= cend[2] < D7E_CITY_CLOSE * 1000 and len(redraw) >= 1 and
          city[2] < cv[2] and cityend[2] >= D7E_CITY_CLOSE * 1000 and cityend[4] == 1 and
          len(rets) == 1 and rets[0][3] == "R:0238:1B44" and rets[0][2] >= cityend[2])
    report(ok, "d7e-city: timeline.log cityview (-1, O19:0000) at %s us, drawn and cycling at once (no fade-in), "
           "cityview_end (O19:0FCF) at %s us, the city screen drawn again (%d), city_end (kind %s: R:0D12:4FE3's VIEW) "
           "at %s us and its return R:0238:1B44, the only one after the view's end's instant" % (
               cv[2] if cv else "-", cend[2] if cend else "-", len(redraw), cityend[4] if cityend else "-",
               cityend[2] if cityend else "-"))
    shows = [x for x in d7a_shows(out) if cv and cityend and cv[2] < x[0] < cityend[2]]
    report(len(shows) > 0 and all((w, h) == (320, 200) for _u, w, h in shows),
           "d7e-city: the DOS profile shows the 320x200 N frame from the view's start to the city screen's end (%d "
           "shows)" % len(shows))
    dc = diag_line(out, "cityview")
    report(dc.get("views") == 1 and dc.get("renders") == 1 and dc.get("citizens", 0) >= 1 and dc.get("texts") == 3 and
           dc.get("back_to_city") == 1 and dc.get("ends") == 2 and dc.get("cell_bad") == 0 and
           dc.get("pic_missing") == 0 and dc.get("unread") == 0 and diag_line(out, "city").get("keys") == 2,
           "d7e-city: presentation-diag `cityview` %s" % " ".join("%s %d" % kv for kv in sorted(dc.items())))
# ---- end of extension D7e ----


# ---- extension D7j (docs/verify/BRIEF-d7.md unit D7j; I-palace; pdos_scn_palace.h) -----------------------------------
# The palace improvement at the end of turn 23 of CAE3540B.SAV with only civ 1 alive (scenarios.py's CONQUEST.SAV):
# the first selection wait takes a press (class W: WaitForKeyOrClick's own logical point, the section under it), the
# style wait the key 1, the last wait after the reveal a press anywhere (class X).  The Windows form loads through the
# Windows title, presses the same keys and clicks where the DOS run gave the core.
D7J_MS = 41000
D7J_SAVE = "PALACE.SAV"
D7J_SPACES = [27500, 28500, 29500, 30500]   # turn 23's units (the load at 25 s; scenarios.py's at 22.5 s + 2.5 s)
D7J_KING = 32500                            # Return on the KING box (ShowTextDialog's MenuZ: I-menu, pass)
D7J_SECTION = 34500                         # the first selection wait (O17:0231; RunPalaceImprovement 1158:0261)
D7J_SECTION_PT = (112, 120)                 # (112 + 12) / 48 + 1 = 3, above y 9Ah
D7J_STYLE = 36500                           # the style wait (O17:06C8): the key 1, style 0
D7J_LAST = 39500                            # the last wait, after the reveal's 146 frames (O17:078D)
D7J_LAST_PT = (20, 190)
D7J_ONE = [("hkey down 31 02 ch 31", "hkey up 31 02")]
D7J_SEQ_FADE = 3                            # PDOS_SEQ_FX_FADE: the return's steps
D7J_SEQ_DISSOLVE = 4                        # PDOS_SEQ_FX_DISSOLVE: the reveal's
D7J_REVEAL = 146                            # G#10(1, 20): ceil(64,000 / 440) frames (M10)
D7J_FADE = 30                               # R:0238:1B44's 5 steps (M5)


def d7j_frame_us(k):
    """M1: frame k of a grid (17,024 PIT clocks of 1,193,182 Hz, rounded up)"""
    return (k * 17024 * 1000000 + 1193181) // 1193182


def d7j_keys(t, k=None):
    down, up = D7J_ONE[0] if k is None else D_KEYS[k]
    return [("at", t, down), ("at", t + 50, up)]


def d7j_common():
    rows = []
    for t in D7J_SPACES:
        rows += d7j_keys(t, "Space")
    return rows + d7j_keys(D7J_KING, "Return") + d7j_keys(D7J_STYLE)


def d7j_click(tr, t, k):
    """the Windows form of the DOS run's produced click k: the press where it went, the release where its release
    went (coreinput.log's WM_LBUTTONDOWN / UP points)"""
    downs = [(int(w[10]), int(w[12])) for w in (l.split() for l in tr["coreinput"]) if len(w) >= 13 and w[4] == "0201"]
    ups = [(int(w[10]), int(w[12])) for w in (l.split() for l in tr["coreinput"]) if len(w) >= 13 and w[4] == "0202"]
    (x, y), (rx, ry) = downs[k], ups[k]
    return [("at", t, "hmouse move %d %d" % (x, y)), ("at", t, "hmouse ldown %d %d" % (x, y)),
            ("at", t + 100, "hmouse lup %d %d" % (rx, ry))]


def d7j_runs(variant, report):
    """extension D7j: the palace improvement's choices (I-palace/press, I-palace/key, I-palace/wait-press) against
    their Windows form; the palace's steps, the reveal's frames, the return and the N frame in the DOS-form run"""
    WORK.mkdir(parents=True, exist_ok=True)
    save = WORK / D7J_SAVE
    # the source save is read in build/gamedata beside build/dosdata (the inputs' build, as execute's --gamedata)
    saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, [("aliveCivsMask", 3)])
    opts = ["--graphics", "dos", "--presented", "1", "--seed-file", "%s=%s" % (save, D7J_SAVE),
            "--file-answer", D7J_SAVE]
    path = WORK / "d7j-palace-dos.hostinput"
    d_write(path, D_LOAD + d7j_common() + d_press(D7J_SECTION, *D7J_SECTION_PT) + d_press(D7J_LAST, *D7J_LAST_PT),
            "d7j-palace: the palace improvement in the DOS profile, a section and the last wait by presses")
    dos_out, rc_dos = execute(variant, "d7j-palace-dos", path, D7J_MS, opts)
    d6fsd_king("d7j-palace-dos", dos_out, "PALACE", report)   # extension D6fSd: the palace's KING box (N canvas)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and r.startswith("I-palace/")]
    e = info["end"]
    report(rows == ["I-palace/press", "I-palace/key", "I-palace/wait-press"] and len(info["clicks"]) == 2 and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7j-palace: the DOS-form actions decided by %s, %d clicks produced at %s (classes W and X)" % (
               " ".join(rows) or "(no I-palace row)", len(info["clicks"]), info["clicks"]))
    win_rows = D_LOAD_W + d7j_common()
    if a is not None and len(info["clicks"]) == 2:
        win_rows += d7j_click(a, D7J_SECTION, 0) + d7j_click(a, D7J_LAST, 1)
    win_path = WORK / "d7j-palace-win.hostinput"
    d_write(win_path, win_rows, "d7j-palace: the palace improvement in the Windows profile, the clicks where the DOS "
            "run gave them")
    win_opts = ["--graphics", "windows"] + opts[2:]
    win_out, rc_win = execute(variant, "d7j-palace-win", win_path, D7J_MS, win_opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7j-palace equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    st = d7a_steps(dos_out)

    def one(seq, op):
        got = [x for x in st if x[0] == seq and x[1] == op]
        return got[0] if len(got) == 1 else None
    pal, cho, sty = one(1, "palace"), one(1, "palace_choice"), one(1, "palace_style")
    rev, rend = one(D7J_SEQ_DISSOLVE, "palace_reveal"), one(D7J_SEQ_DISSOLVE, "palace_reveal_end")
    end, ret = one(1, "palace_end"), one(D7J_SEQ_FADE, "return")
    fend = one(D7J_SEQ_FADE, "return_fade_end")
    ok = (None not in (pal, cho, sty, rev, rend, end, ret, fend) and pal[3] == "O17:0000" and pal[4] == 124 and
          cho[4] == 3 and cho[2] >= D7J_SECTION * 1000 and sty[4] == 0 and sty[2] >= D7J_STYLE * 1000 and
          rev[2] == sty[2] and rev[3] == "O17:0780" and rend[4] == D7J_REVEAL and
          rend[2] == rev[2] + d7j_frame_us(D7J_REVEAL) and end[3] == "O17:07DC" and end[4] == 1 and
          end[2] >= D7J_LAST * 1000 and ret[3] == "R:0238:1B44" and ret[4] == 1 and ret[2] == end[2] and
          fend[4] == D7J_FADE and fend[2] == ret[2] + d7j_frame_us(D7J_FADE))
    report(ok, "d7j-palace: timeline.log palace (O17:0000, row 124) at %s us, choice %s, style %s, the reveal "
           "G#10(1, 20) from %s us to frame %s at %s us, palace_end (exit kind %s) at %s us, the return's fade "
           "from black ending at frame %s" % (pal[2] if pal else "-", cho[4] if cho else "-", sty[4] if sty else "-",
                            rev[2] if rev else "-", rend[4] if rend else "-", rend[2] if rend else "-",
                            end[4] if end else "-", end[2] if end else "-", fend[4] if fend else "-"))
    shows = d7a_shows(dos_out)
    during = [x for x in shows if pal and end and pal[2] <= x[0] < end[2]]
    after = [x for x in shows if end and x[0] > end[2]]
    report(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(after) > 0 and
           all((w, h) != (320, 200) for _u, w, h in after),
           "d7j-palace: the DOS profile shows the 320x200 N frame from the palace's start to its end (%d shows), the A "
           "frame after it (%d shows)" % (len(during), len(after)))
    dr = diag_line(dos_out, "palace")
    report(dr.get("improvements") == 1 and dr.get("ends") == 1 and dr.get("reveals") == 1 and
           dr.get("reveal_frames") == D7J_REVEAL and dr.get("previews") == 1 and dr.get("prompts") == 1 and
           dr.get("labels", 0) >= 1 and dr.get("pieces", 0) >= 1 and dr.get("pic_missing") == 0 and
           dr.get("yofs_out") == 0 and dr.get("unread") == 0,
           "d7j-palace: presentation-diag `palace` %s" % " ".join("%s %d" % kv for kv in sorted(dr.items())))
# ---- end of extension D7j ----
# ---- extension D7l (docs/verify/BRIEF-d7.md unit D7l; I-space; pdos_scn_space.h) --------------------------------------
# World > Spaceships from the loaded CAE3540B.SAV with spaceshipFlags |= 200h (civ 1 has started a ship, so command 506
# is enabled; scenarios.py's SHIP.SAV): "Which nation?" (MenuZ) takes Return (civ 1), the spaceship screen waits
# (displayTicks < 0), and the Space ends it: DOS ends at any key (O18:0B25..0B4C), the core only at a character or a
# left click, so I-space/end turns the key into a click in the spaceship window (q_now_wnd: move, press and release at
# once).  The Windows form presses the same keys and clicks where the DOS run gave the core, at the Space's instant.
D7L_MS = 38000
D7L_SAVE = "SHIP.SAV"
D7L_MENU = 28000                            # Alt+W (the World menu), then s (Spaceships, command 506) at +500
D7L_NATION = 31000                          # Return on "Which nation?" (ShowSpaceshipOfChosenNation's MenuZ)
D7L_END = 34000                             # Space on the spaceship screen (its wait: O18:0AF3)
D7L_CHOOSE = 29000                          # extension D6fS-b: Return on the DOS WORLD box's SpaceShips row, which
                                            # s only highlights (R:1D05:03FD; Return chooses, R:1D05:0377)
D7L_KEYS = {"Alt": ("hkey down 12 38 alt", "hkey up 12 38"), "W": ("hkey down 57 11 alt ch 77", "hkey up 57 11"),
            "s": ("hkey down 53 1F ch 73", "hkey up 53 1F")}
D7L_SEQ_FADE = 3                            # PDOS_SEQ_FX_FADE: the screen's own steps and the return's
D7L_FADE = 30                               # R:0238:1B44's 5 steps (M5)


def d7l_common():
    """the World menu's Spaceships (Alt held around W, then s) and Return on "Which nation?" (extension D6fS-b: the
    DOS form only, with Return on the DOS WORLD box's highlighted SpaceShips row at D7L_CHOOSE)"""
    return ([("at", D7L_MENU, D7L_KEYS["Alt"][0]), ("at", D7L_MENU + 50, D7L_KEYS["W"][0]),
             ("at", D7L_MENU + 100, D7L_KEYS["W"][1]), ("at", D7L_MENU + 150, D7L_KEYS["Alt"][1]),
             ("at", D7L_MENU + 500, D7L_KEYS["s"][0]), ("at", D7L_MENU + 550, D7L_KEYS["s"][1])] +
            d_key(D7L_CHOOSE, "Return") +                         # extension D6fS-b
            d_key(D7L_NATION, "Return"))


D7L_ACTS = [D7L_MENU, D7L_MENU + 50, D7L_MENU + 100, D7L_MENU + 150, D7L_MENU + 500, D7L_MENU + 550, D7L_CHOOSE,
            D7L_CHOOSE + 50]                # extension D6fS-b: the DOS form's menu actions (f6_replay's times)


def d7l_downs(tr, t):
    """extension D6fS-b: the DOS run's WM_LBUTTONDOWN points posted at or after t (ms)"""
    return [(int(w[10]), int(w[12])) for w in (l.split() for l in (tr or {}).get("coreinput", []))
            if len(w) >= 13 and w[4] == "0201" and int(w[2]) >= t * 1000]


def d7l_click(tr, t, k):
    """the Windows form of the DOS run's produced click k (a q_now_wnd click: move, press and release at one
    instant): coreinput.log's WM_LBUTTONDOWN and UP points, all at t (extension D6fS-b: k counts the clicks posted
    at or after t)"""
    downs = [(int(w[10]), int(w[12])) for w in (l.split() for l in tr["coreinput"])
             if len(w) >= 13 and w[4] == "0201" and int(w[2]) >= t * 1000]     # extension D6fS-b: from t
    ups = [(int(w[10]), int(w[12])) for w in (l.split() for l in tr["coreinput"])
           if len(w) >= 13 and w[4] == "0202" and int(w[2]) >= t * 1000]       # extension D6fS-b: from t
    (x, y), (rx, ry) = downs[k], ups[k]
    return [("at", t, "hmouse move %d %d" % (x, y)), ("at", t, "hmouse ldown %d %d" % (x, y)),
            ("at", t, "hmouse lup %d %d" % (rx, ry))]


def d7l_runs(variant, report):
    """extension D7l: the spaceship screen's end (I-space/end) against its Windows form; the screen's open and end,
    the return and the N frame in the DOS-form run"""
    WORK.mkdir(parents=True, exist_ok=True)
    save = WORK / D7L_SAVE
    saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, [("spaceshipFlags", "|=0x200")])
    opts = ["--graphics", "dos", "--presented", "1", "--seed-file", "%s=%s" % (save, D7L_SAVE),
            "--file-answer", D7L_SAVE]
    path = WORK / "d7l-space-dos.hostinput"
    d_write(path, D_LOAD + d7l_common() + d_key(D7L_END, "Space"),
            "d7l-space: World > Spaceships in the DOS profile, the screen ended by Space")
    dos_out, rc_dos = execute(variant, "d7l-space-dos", path, D7L_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and r.startswith("I-space/")]
    e = info["end"]
    ends = d7l_downs(a, D7L_END)                  # extension D6fS-b: the first click is the DOS WORLD box's choice
    report(rows == ["I-space/end"] and len(info["clicks"]) == 2 and len(ends) == 1 and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7l-space: the DOS-form Space decided by %s, %d clicks produced at %s (the DOS WORLD box's SpaceShips "
           "row, then a click in the spaceship window)" % (
               " ".join(rows) or "(no I-space row)", len(info["clicks"]), info["clicks"]))
    # extension D6fS-b: the Windows form replays the DOS run's posted menu input, then Return on "Which nation?"
    win_rows = D_LOAD_W + f6_replay(a, D7L_ACTS, D7L_NATION) + d_key(D7L_NATION, "Return")
    if a is not None and len(ends) == 1:
        win_rows += d7l_click(a, D7L_END, 0)
    win_path = WORK / "d7l-space-win.hostinput"
    d_write(win_path, win_rows, "d7l-space: World > Spaceships in the Windows profile, the click where the DOS run "
            "gave it")
    win_opts = ["--graphics", "windows"] + opts[2:]
    win_out, rc_win = execute(variant, "d7l-space-win", win_path, D7L_MS, win_opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7l-space equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    st = d7a_steps(dos_out)

    def one(seq, op):
        got = [x for x in st if x[0] == seq and x[1] == op]
        return got[0] if len(got) == 1 else None
    sp, end = one(1, "space"), one(1, "space_end")
    ret, fend = one(D7L_SEQ_FADE, "return"), one(D7L_SEQ_FADE, "return_fade_end")
    ok = (None not in (sp, end, ret, fend) and sp[3] == "O18:0000" and sp[4] == 78 and end[3] == "O18:016D" and
          end[4] == 1 and end[2] >= D7L_END * 1000 and ret[3] == "R:0238:1B44" and ret[4] == 1 and
          ret[2] == end[2] and fend[4] == D7L_FADE and fend[2] == ret[2] + d7j_frame_us(D7L_FADE))
    report(ok, "d7l-space: timeline.log space (O18:0000, row %s) at %s us, space_end (exit kind %s) at %s us, the "
           "return's fade from black ending at frame %s" % (sp[4] if sp else "-", sp[2] if sp else "-",
                                                             end[4] if end else "-", end[2] if end else "-",
                                                             fend[4] if fend else "-"))
    shows = d7a_shows(dos_out)
    # after the open's instant: a tick at that instant may show the frame before it (the scene's view follows it)
    during = [x for x in shows if sp and end and sp[2] < x[0] < end[2]]
    after = [x for x in shows if end and x[0] > end[2]]
    report(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(after) > 0 and
           all((w, h) != (320, 200) for _u, w, h in after),
           "d7l-space: the DOS profile shows the 320x200 N frame from the screen's open to its end (%d shows), the A "
           "frame after it (%d shows)" % (len(during), len(after)))
    dr = diag_line(dos_out, "space")
    report(dr.get("opens") == 1 and dr.get("ends") == 1 and dr.get("star_frames", 0) >= 1 and
           dr.get("stars", 0) >= 1 and dr.get("copies", 0) >= 1 and dr.get("labels") == 0 and
           dr.get("erases") == 0 and dr.get("holds97") == 0 and dr.get("pic_missing") == 0 and
           dr.get("unread") == 0,
           "d7l-space: presentation-diag `space` %s" % " ".join("%s %d" % kv for kv in sorted(dr.items())))
# ---- end of extension D7l ----

# ---- extension D7m (docs/verify/BRIEF-d7.md unit D7m; I-report, I-menu; pdos_scn_end.h) ------------------------------
# The end of the game on the conquest route (scenarios.py's p4-conquest 2.5 s later, as D7j's: an edited copy of
# CAE3540B.SAV with aliveCivsMask 3, loaded at 25 s through the Windows title; the palace improvement by keys, the
# newspaper and the conqueror ending by Space).  Both runs show the Windows profile until the DOS-form run's profile
# chord at D7M_CHORD, in the power graph's wait; from there the DOS form: Space closes the graph (I-report/key), the
# replay question three times (D5b's box: the item's letter, I-menu/hotkey, then Return): Quick Replay (its view, Space
# in its wait), Write Replay to Disk (the second --file-answer; the view from PlayReplay), No replay (item 0, where the
# bar opens: its n is consumed, I-menu/key, as R:1D05:03FD searches the hotkeys below the bar only; Return chooses
# it); then Space on the score, the rating and the Hall of Fame.  The Windows form presses the letters the DOS form
# produced, at the same times.
D7M_MS = 82500
D7M_SAVE = "ENDGAME.SAV"
D7M_REP = "REPLAY.REP"
D7M_CHORD = 45000                           # the power graph's wait (the end sequence at 44.5 s)
D7M_OWN = {"w": ("hkey down 57 11 ch 77", "hkey up 57 11"), "W": ("hkey down 57 11 ch 57", "hkey up 57 11")}
D7M_SPACES = [27500, 28500, 29500, 30500]   # turn 23's units
D7M_PRE = [(32500, "Return"), (34500, "1"), (36500, "1"), (38500, "Space"), (41500, "Space"), (44500, "Space")]
D7M_GRAPH = 46500                           # Space: the power graph's wait
D7M_ASK = [(48500, "q", "Q"), (54500, "w", "W"), (57500, "n", None)]  # each with Return 500 ms later; n: none made
D7M_QUICK_WAIT = 52500                      # Space: the quick replay's wait (RunReplayMenu's WaitForKeyOrClick)
D7M_TAIL = [60500, 63500, 66500, 69500, 72500]   # Space: the score, the rating, the Hall of Fame, ...


def d7m_keys():
    """the keys of the d7m rows: D7j's 1, D_KEYS' n, q, Q, Space and Return (defined further down), w, W, N"""
    keys = {"1": D7J_ONE[0], "n": D_KEYS["N"], "q": D_KEYS["q"], "Q": D_KEYS["Q"], "Space": D_KEYS["Space"],
            "Return": D_KEYS["Return"]}
    keys.update(D7M_OWN)
    return keys


def d7m_key(t, k, dt=50):
    down, up = d7m_keys()[k]
    return [("at", t, down), ("at", t + dt, up)]


def d7m_pair(t, k):
    """a produced key: press and release at the user's action's time"""
    down, up = d7m_keys()[k]
    return [("at", t, down), ("at", t, up)]


def d7m_rows(dos):
    rows = list(D_LOAD_W)
    for t in D7M_SPACES:
        rows += d7m_key(t, "Space")
    for t, k in D7M_PRE:
        rows += d7m_key(t, k)
    if dos:
        rows += d_chord(D7M_CHORD)
    rows += d7m_key(D7M_GRAPH, "Space") + d7m_key(D7M_QUICK_WAIT, "Space")
    for t, user, made in D7M_ASK:
        rows += (d7m_key(t, user) if dos else d7m_pair(t, made) if made else []) + d7m_key(t + 500, "Return")
    for t in D7M_TAIL:
        rows += d7m_key(t, "Space")
    return rows


def d7m_runs(variant, report):
    """extension D7m: the end of the game in the DOS profile (the power graph, the replay question three times, the
    replay's views, the score and the rating) against its Windows form; the steps, the replay files and the diag line"""
    WORK.mkdir(parents=True, exist_ok=True)
    save = WORK / D7M_SAVE
    saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, [("aliveCivsMask", 3)])
    opts = ["--graphics", "windows", "--presented", "1", "--seed-file", "%s=%s" % (save, D7M_SAVE),
            "--file-answer", D7M_SAVE, "--file-answer", D7M_REP]
    path = WORK / "d7m-end-dos.hostinput"
    d_write(path, d7m_rows(True), "d7m-end: the end of the game, the DOS profile from the power graph")
    dos_out, rc_dos = execute(variant, "d7m-end-dos", path, D7M_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None]
    e = info["end"]
    want = ["I-report/key", "I-menu/hotkey", "I-menu/return-escape", "I-report/key", "I-menu/hotkey",
            "I-menu/return-escape", "I-menu/key", "I-menu/return-escape", "I-report/key", "I-report/key"]
    report(subsequence(rows, want) and rows.count("I-menu/hotkey") == 2 and rows.count("I-menu/key") == 1 and
           not info["clicks"] and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7m-end: the DOS-form actions decided by %s (the graph's, the question's three times, the replay's wait, "
           "the score's and the rating's)" % (" ".join(rows) or "(no row)"))
    win_path = WORK / "d7m-end-win.hostinput"
    d_write(win_path, d7m_rows(False), "d7m-end: the end of the game in the Windows profile, the letters the DOS run "
            "produced")
    win_out, rc_win = execute(variant, "d7m-end-win", win_path, D7M_MS, opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7m-end equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    reps = [BUILD / "run" / ("adapt-" + n) / D7M_REP for n in ("d7m-end-dos", "d7m-end-win")]
    report(all(r.is_file() for r in reps) and reps[0].read_bytes() == reps[1].read_bytes(),
           "d7m-end: Write Replay to Disk wrote the same %s in both forms (%s bytes)" % (
               D7M_REP, reps[0].stat().st_size if reps[0].is_file() else "-"))
    st = d7a_steps(dos_out)

    def ops(op):
        return [x for x in st if x[0] == D7A_SEQ_INTRO and x[1] == op]
    starts = ops("report")
    rep = [(x[3], x[4]) for x in starts]
    gr, rt, rp, df, qu = ops("report_graph"), ops("report_rating"), ops("report_replay"), ops("report_defer"), \
        ops("report_quiet")
    ends = ops("report_end")
    # extension D7n: the conqueror ending (row 114, O9:0DDE) opens first, before the chord (no conquered leader: the
    # save's replay-log conquests are not the human's), with its own report_end
    ok = (rep == [("O9:0DDE", 114), ("O12:0573", 122), ("O9:0000", 103), ("O9:0000", 103), ("O20:0CA9", 75),
                  ("O3:065D", 120)] and
          len(gr) == 1 and gr[0][3] == "O12:0733" and gr[0][4] > 0 and gr[0][2] < D7M_GRAPH * 1000 and
          len(rp) == 2 and all(x[3] == "O9:0113" and x[4] > 0 for x in rp) and
          len(df) == 1 and df[0][2] >= D7M_ASK[1][0] * 1000 and df[0][2] <= rp[1][2] and
          st.index(df[0]) < st.index(rp[1]) and not qu and
          len(rt) == 1 and rt[0][3] == "O3:065D" and 0 <= rt[0][4] <= 19 and
          len(ends) == 6 and [x[3] for x in ends].count("O9:0877") == 2)            # extension D7n: 5 -> 6
    report(ok, "d7m-end: timeline.log report %s; report_graph %s; report_replay %s; report_defer %s; report_rating "
           "%s; report_end %s" % (rep, [x[4] for x in gr], [x[4] for x in rp], [x[2] for x in df],
                                  [x[4] for x in rt], [x[3] for x in ends]))
    shows = d7a_shows(dos_out)
    spans = [(s0[2], e0[2]) for s0, e0 in zip(starts, ends)]
    n_in = [sum(1 for u, w, h in shows if lo <= u < hi and (w, h) == (320, 200)) for lo, hi in spans]
    report(len(spans) == 6 and all(n > 0 for n in n_in[2:]),   # extension D7n: the ending's view, before the chord
           "d7m-end: the 320x200 N frame shown in each view after the chord (%s shows)" % n_in)
    dr = diag_line(dos_out, "report")
    report(dr.get("graphs") == 1 and dr.get("graph_segments", 0) > 0 and dr.get("ratings") == 1 and
           dr.get("replays") == 2 and dr.get("menu_same") == 3 and dr.get("menu_differs") == 0 and
           dr.get("fame_palettes") == 1 and dr.get("end_unread") == 0,
           "d7m-end: presentation-diag `report` %s" % " ".join("%s %d" % kv for kv in sorted(dr.items())))
# ---- end of extension D7m ----
# ---- extension D7k (docs/verify/BRIEF-d7.md unit D7k; I-menu; pdos_scn_leader.h) -------------------------------------
# The diplomatic audience of the loaded CAE3540B.SAV (load-save.script's, 2.5 s later as D7j's: turn 23's units moved
# with Space, then the Zulu emissary's question at about 33 s; the DOS form: its re-skinned box): Return answers Yes,
# Shaka of the Zulus' audience opens at once (the leader screen), Return takes the greeting (I-menu/return-escape:
# passed), the treaty offer's choice (Reject, Accept) is a press and release on the DOS box's row of Accept
# (I-menu/press, I-menu/release: a click on the core's item control at the release and Return at the release sync) and
# the later speeches take Return.  The Windows form loads through the Windows title, presses the same keys and clicks
# where the DOS run gave the core.  The row's N point comes from the `leader` line of a calibration run (the same keys,
# the choice by its letter a and Return; presentation-diag's box_x, box_y, box_first, box_h: the leader box with the
# most rows, at DOS's (36, 139); the row k's middle at y + 4 + (first + k) h + h / 2, R:1D05:018A..019E).
D7K_MS = 48000
D7K_SPACES = [29500, 30500, 31500, 32500]   # turn 23's units (the load at 25 s)
D7K_EMISSARY = 33500                        # Return: the emissary's question (Yes); the audience opens
D7K_FIRST = 34500                           # Return on the greeting (its MenuZ: no item)
D7K_CHOICE = 35500                          # the treaty offer's choice (the calibration: its letter, Return at + 500)
D7K_LATER = [37500, 39500, 41500, 43500]    # Return on the later speeches
D7K_LETTER = ("hkey down 41 1E ch 61", "hkey up 41 1E")   # a: Accept (load-save.script's choice)
D7K_ROW = 1                                 # the DOS row the click chooses (Accept; row 0 is Reject)


def d7k_common(choice):
    rows = []
    for t in D7K_SPACES:
        rows += d_key(t, "Space")
    rows += d_key(D7K_EMISSARY, "Return") + d_key(D7K_FIRST, "Return") + choice
    for t in D7K_LATER:
        rows += d_key(t, "Return")
    return rows


def d7k_letter(t):
    return [("at", t, D7K_LETTER[0]), ("at", t + 50, D7K_LETTER[1])]


def d7k_runs(variant, report):
    """extension D7k: the audience's choice box (I-menu) in the DOS form against its Windows form; the leader screen's
    steps, the N frame and the diag line in the DOS-form runs"""
    WORK.mkdir(parents=True, exist_ok=True)
    opts = ["--graphics", "dos", "--presented", "1", "--file-answer", "CAE3540B.SAV"]
    cal_path = WORK / "d7k-leader-cal.hostinput"
    d_write(cal_path, D_LOAD + d7k_common(d7k_letter(D7K_CHOICE) + d_key(D7K_CHOICE + 500, "Return")),
            "d7k-leader-cal: the audience in the DOS profile, the treaty offer's choice by its letter")
    cal_out, rc_cal = execute(variant, "d7k-leader-cal", cal_path, D7K_MS, opts)
    cal = diag_line(cal_out, "leader")
    ca = trace(cal_out)
    cinfo = d_info(cal_out, ca)
    crows = [r for r in cinfo["rows"] if r is not None and r.startswith("I-menu/")]
    report(rc_cal == 0 and cal.get("screens") == 1 and cal.get("ends") == 1 and cal.get("boxes", 0) >= 2 and
           cal.get("box_y") == 139 and cal.get("box_x") == 36 and cal.get("box_h") == 8 and
           cal.get("box_rows", 0) >= 2 and cal.get("unread") == 0 and cal.get("pic_missing") == 0 and
           "I-menu/hotkey" in crows,
           "d7k-leader-cal: the leader screen and its boxes (%s; decisions %s)" % (
               " ".join("%s %d" % kv for kv in sorted(cal.items())), " ".join(crows) or "-"))
    if not all(k in cal for k in ("box_x", "box_y", "box_first", "box_h")) or cal.get("box_h", 0) <= 0:
        report(False, "d7k-leader: no box place from d7k-leader-cal")
        return
    pt = (cal["box_x"] + 10, cal["box_y"] + 4 + (cal["box_first"] + D7K_ROW) * cal["box_h"] + cal["box_h"] // 2)
    path = WORK / "d7k-leader-dos.hostinput"
    d_write(path, D_LOAD + d7k_common(d_press(D7K_CHOICE, *pt)),
            "d7k-leader: the audience in the DOS profile, the treaty offer's choice by a press on its DOS row")
    dos_out, rc_dos = execute(variant, "d7k-leader-dos", path, D7K_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and r.startswith("I-menu/")]
    e = info["end"]
    report(rc_dos == 0 and "I-menu/press" in rows and "I-menu/release" in rows and len(info["clicks"]) == 1 and
           len(info["rel"]) == 1 and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7k-leader: the DOS-form choice at the N point %s decided by %s, %d click produced at %s" % (
               pt, " ".join(rows) or "(no I-menu row)", len(info["clicks"]), info["clicks"]))
    win_rows = D_LOAD_W + d7k_common([])
    if a is not None and info["clicks"] and info["rel"]:
        win_rows += d_click_at(info, D7K_CHOICE + 100) + d_pair("sync", info["rel"][0], "Return")
    win_path = WORK / "d7k-leader-win.hostinput"
    d_write(win_path, win_rows, "d7k-leader: the audience in the Windows profile, the click where the DOS run gave it "
            "and Return at the release sync")
    win_opts = ["--graphics", "windows"] + opts[2:]
    win_out, rc_win = execute(variant, "d7k-leader-win", win_path, D7K_MS, win_opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7k-leader equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    st = d7a_steps(dos_out)

    def one(seq, op):
        got = [x for x in st if x[0] == seq and x[1] == op]
        return got[0] if len(got) == 1 else None
    led, end, ret = one(1, "leader"), one(1, "leader_end"), one(D7J_SEQ_FADE, "return")
    fend = one(D7J_SEQ_FADE, "return_fade_end")
    ok = (None not in (led, end, ret, fend) and led[3] == "O6:1D2B" and led[2] >= D7K_EMISSARY * 1000 and
          end[3] == "O6:16B9" and end[4] == 1 and end[2] > led[2] and ret[3] == "R:0238:1B44" and ret[4] == 1 and
          ret[2] >= end[2] and fend[4] == D7J_FADE and fend[2] == ret[2] + d7j_frame_us(D7J_FADE))
    report(ok, "d7k-leader: timeline.log leader (O6:1D2B, civ %s) at %s us, leader_end (O6:16B9, exit kind %s) at %s "
           "us, the return's fade from black from %s us ending at frame %s" % (
               led[4] if led else "-", led[2] if led else "-", end[4] if end else "-", end[2] if end else "-",
               ret[2] if ret else "-", fend[4] if fend else "-"))
    shows = d7a_shows(dos_out)
    # the A frame's last tick at the screen's start (the same us) precedes the N frame's view
    during = [x for x in shows if led and end and led[2] < x[0] < end[2]]
    after = [x for x in shows if ret and x[0] > ret[2]]
    report(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(after) > 0 and
           all((w, h) != (320, 200) for _u, w, h in after),
           "d7k-leader: the DOS profile shows the 320x200 N frame from the leader screen's start to its end "
           "(%d shows), the A frame after the return (%d shows)" % (len(during), len(after)))
    dr = diag_line(dos_out, "leader")
    report(dr.get("screens") == 1 and dr.get("composed") == 1 and dr.get("ends") == 1 and dr.get("absorbed", 0) > 0 and
           dr.get("pic_missing") == 0 and dr.get("table_bad") == 0 and dr.get("frame_bad") == 0 and
           dr.get("unread") == 0 and dr.get("boxes", 0) >= 2 and dr.get("box_y") == 139 and dr.get("box_h") == 8,
           "d7k-leader: presentation-diag `leader` %s" % " ".join("%s %d" % kv for kv in sorted(dr.items())))
    rp = diag_line(dos_out, "replay")
    report(rp.get("leader", 0) > 0 and rp.get("text_boxes", -1) == 0,
           "d7k-leader: the replay draws nothing on the leader screen's shadows (replay leader %s, text_boxes %s)" % (
               rp.get("leader"), rp.get("text_boxes")))
    for nm, o in (("d7k-leader-cal", cal_out), ("d7k-leader-dos", dos_out)):   # extension D6fSd: DOS's KING texts
        d6fsd_sections(nm, o, D6FSD_LEADER_PAIRED, D6FSD_LEADER_UNPAIRED, report)
# ---- end of extension D7k ----


# ---- extension D7f (docs/verify/BRIEF-d7.md unit D7f; I-menu/list-*, I-text; pdos_rdlg.h) ----------------------------
# Rome's city screen of S3 (open from S3's Return at 52,000 ms to its Return at 55,000 ms; d7d-city) in the DOS
# profile: c opens the production list (dialog 140), b the buy question (R:0D12:4CDF..4E37, a MenuZ box), r the rename
# prompt (dialog 137); in d7f-find Escape closes the city screen and / opens Find City (dialog 131) on the map.  A DOS
# box's Return is decided by I-menu/list-key: a click on the core's item under the DOS bar, then Return at the click's
# release (LB_DONE / LB_SEL; the buy box: MZ).  The prompt's keys pass (I-text).  d7f-stack loads D7j's edited save
# (turn 23) with the DOS graphics and clicks the square of the Legion and the Cavalry (map 66, 11; MoveCivUnits
# 11F0:0BFA: dialog 141), then row 0 of the DOS popup (the popup stays: two units) and Return.  The Windows form posts
# the letters the city screen received (the DOS run's WM_CHAR, hchar), clicks where the DOS run gave the core and
# presses Return at the release's sync (the stack: the produced click and Return at the DOS run's instants).
D7F_MS = 56500
D7F_KEY = 52700                             # the city screen's letter
D7F_RETURN = 55000                          # S3's Return: the box's choice (prod, buy) or the prompt's (name)
D7F_TYPE = (53500, 54000)                   # d7f-name: A and b typed into the prompt
D7F_FIND_MS = 57500
D7F_FIND_ESC = 53000                        # Escape on the city screen (S3's lines from 52,700 ms dropped)
D7F_FIND_SLASH = 54000                      # / on the map: Find City
D7F_FIND_DOWN = 55000                       # Down: one city, the bar stays (a view action; the harness presents)
D7F_FIND_RETURN = 56000
D7F_CHAR = {"c": ("hkey down 43 2E ch 63", "hkey up 43 2E", "hchar 63"),
            "b": ("hkey down 42 30 ch 62", "hkey up 42 30", "hchar 62"),
            "r": ("hkey down 52 13 ch 72", "hkey up 52 13", "hchar 72")}
D7F_SLASH = ["hkey down BF 35 ch 2F", "hkey up BF 35"]
D7F_STACK_MS = 33000
D7F_STACK_SAVE = "STACK.SAV"
D7F_STACK_TILE = (411, 183)                 # the host point of map square (66, 11) (640x480, the A frame)
D7F_STACK_CLICK = 28000                     # turn 23's first unit waits (D7j's load at 25 s)
D7F_STACK_ROW = 29000
D7F_STACK_ROW_PT = (300, 225)               # row 0 of the DOS popup at 2x on A (R:0866:21C6..21EF)
D7F_STACK_RETURN = 31000


def d7f_s3(case, lines, dos):
    """an S3 case's host lines (dos: the DOS form with the chord; else the Windows form's common part)"""
    if case["key"] is None:
        rows = [("at", t, f) for t, f in lines if t < D7F_KEY]
        rows += d_key(D7F_FIND_ESC, "Escape") + [("at", D7F_FIND_SLASH, D7F_SLASH[0]),
                                                  ("at", D7F_FIND_SLASH + 50, D7F_SLASH[1])]
        if dos:
            rows += d_key(D7F_FIND_DOWN, "Down") + d_key(D7F_FIND_RETURN, "Return")
    else:
        rows = [("at", t, f) for t, f in lines if t < D7F_MS and (dos or case["key"] == "r" or t // 100 != 550)]
        k = D7F_CHAR[case["key"]]
        rows += [("at", D7F_KEY, k[0]), ("at", D7F_KEY + 50, k[1])] if dos else [("at", D7F_KEY, k[2])]
        if case["key"] == "r":
            rows += d_key(D7F_TYPE[0], "A") + d_key(D7F_TYPE[1], "b")
    return rows + (d_chord(D6D_SWITCH_MS) if dos else [])


def d7f_s3_win(case, lines, info):
    rows = d7f_s3(case, lines, False)
    if case["nclicks"]:
        rows += win_click(D7F_FIND_RETURN if case["key"] is None else D7F_RETURN, *info["clicks"][-1])
    if case.get("ret"):
        rows += d_pair("sync", info["rel"][-1], "Return")
    return rows


def d7f_tile():
    x, y = D7F_STACK_TILE
    return [("at", D7F_STACK_CLICK, "hmouse move %d %d" % (x, y)),
            ("at", D7F_STACK_CLICK, "hmouse ldown %d %d" % (x, y)),
            ("at", D7F_STACK_CLICK + 100, "hmouse lup %d %d" % (x, y))]


def d7f_stack_dos():
    x, y = D7F_STACK_ROW_PT
    return D_LOAD + d7f_tile() + [("at", D7F_STACK_ROW, "hmouse move %d %d" % (x, y)),
                                  ("at", D7F_STACK_ROW, "hmouse ldown %d %d" % (x, y)),
                                  ("at", D7F_STACK_ROW + 100, "hmouse lup %d %d" % (x, y))] + \
        d_key(D7F_STACK_RETURN, "Return")


def d7f_stack_win(info):
    x, y = D7F_STACK_ROW_PT
    return D_LOAD_W + d7f_tile() + [("at", D7F_STACK_ROW, "hmouse move %d %d" % (x, y))] + \
        win_click(D7F_STACK_ROW, *info["clicks"][-1]) + d_pair("at", D7F_STACK_RETURN, "Return")


D7F_CASES = [
    {"name": "d7f-prod", "key": "c", "rows": ["I-city/key", "I-menu/list-key"], "pend": (1, 5, 1), "nclicks": 1,
     "ret": True, "diag": {"creates": 2, "shows": 2, "keys": 1, "picks": 5, "escapes": 0, "refused": 0},
     "frame": (320, 200), "span": (D7F_KEY, D7F_RETURN),
     "what": "the production list's Return: item 0 (the bar's row) clicked, Return at LB_DONE"},
    {"name": "d7f-buy", "key": "b", "rows": ["I-city/key", "I-menu/list-key"], "pend": (1, 1, 1), "nclicks": 1,
     "ret": True, "diag": {"creates": 2, "shows": 2, "keys": 1, "picks": 0, "escapes": 0, "refused": 0},
     "frame": (320, 200), "span": (D7F_KEY, D7F_RETURN),
     "what": "the buy question's Return: Yes (the bar's row) clicked, Return at the release"},
    {"name": "d7f-name", "key": "r", "rows": ["I-city/key", "I-text/*", "I-text/*", "I-text/edit/core-ready"],
     "pend": (0, 0, 0), "nclicks": 0,
     "diag": {"creates": 2, "shows": 2, "keys": 0, "picks": 0, "escapes": 0, "refused": 0},
     "frame": (320, 200), "span": (D7F_KEY, D7F_RETURN),
     "what": "the rename prompt: A, b and Return passed"},
    {"name": "d7f-find", "key": None, "ms": D7F_FIND_MS, "rows": ["I-city/key", "I-play/key", "I-menu/list-key",
                                                                 "I-menu/list-key"],
     "pend": (1, 5, 1), "nclicks": 0, "ret": True,
     "diag": {"creates": 2, "shows": 2, "keys": 2, "picks": 5, "escapes": 0, "refused": 0},
     "frame": (640, 480), "span": (D7F_FIND_SLASH, D7F_FIND_RETURN),
     "what": "Find City's Down (one city: the bar stays) and Return: Rome (the bar's item, already the list's "
             "selection: no click), Return at LB_SEL"},
    {"name": "d7f-stack", "key": None, "ms": D7F_STACK_MS, "from": D7F_STACK_CLICK,
     "rows": ["I-play/press", "I-menu/list-press", "I-menu/list-key"], "pend": (0, 0, 0), "nclicks": 2,
     "diag": {"creates": 1, "shows": 1, "keys": 1, "presses": 1, "wakes": 1, "picks": 0, "escapes": 0, "refused": 0},
     "frame": (640, 480), "span": (D7F_STACK_CLICK + 200, D7F_STACK_RETURN),
     "what": "the unit stack popup: row 0 (the Legion) clicked at the core's row 0 (the popup stays: two units), "
             "Return its OK"},
]


def d7f_runs(variant, lines, extra, report):
    """extension D7f: the DOS list, buy, entry and stack boxes (I-menu/list-*, I-text) against their Windows forms"""
    WORK.mkdir(parents=True, exist_ok=True)
    save = WORK / D7F_STACK_SAVE
    saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, [("aliveCivsMask", 3)])   # D7j's edit
    s3_opts = extra + ["--presented", "1"]
    st_opts = ["--presented", "1", "--seed-file", "%s=%s" % (save, D7F_STACK_SAVE), "--file-answer", D7F_STACK_SAVE]

    def run_one(job):
        case, form, path = job
        if case["name"] == "d7f-stack":
            opts = ["--graphics", "dos" if form == "dos" else "windows"] + st_opts
        else:
            opts = s3_opts
        out, rc = execute(variant, "%s-%s" % (case["name"], form), path, case.get("ms", D7F_MS), opts)
        return case["name"], out, rc

    jobs = []
    for case in [c for c in D7F_CASES if not D7_REPRESENTATIVE or c["name"] == "d7f-buy"]:   # extension D7o
        path = WORK / ("%s-dos.hostinput" % case["name"])
        rows = d7f_stack_dos() if case["name"] == "d7f-stack" else d7f_s3(case, lines, True)
        d_write(path, rows, case["name"] + " in DOS form (extension D7f)")
        jobs.append((case, "dos", path))
    with concurrent.futures.ThreadPoolExecutor(max_workers=5) as ex:
        dos = {name: (out, rc) for name, out, rc in ex.map(run_one, jobs)}
    jobs = []
    infos = {}
    for case in [c for c in D7F_CASES if not D7_REPRESENTATIVE or c["name"] == "d7f-buy"]:   # extension D7o
        out, rc = dos[case["name"]]
        a = trace(out)
        info = d_info(out, a)
        infos[case["name"]] = (info, a, out, rc)
        if len(info["clicks"]) < case["nclicks"] or (case.get("ret") and not info["rel"]):
            report(False, "%s: the DOS-form run produced no click or release to pair (adapt.log: %s)" % (
                case["name"], " ".join(r or "-" for r in info["rows"]) or "no decision"))
            continue
        win = d7f_stack_win(info) if case["name"] == "d7f-stack" else d7f_s3_win(case, lines, info)
        path = WORK / ("%s-win.hostinput" % case["name"])
        d_write(path, win, case["name"] + " in Windows form (extension D7f)")
        jobs.append((case, "win", path))
    with concurrent.futures.ThreadPoolExecutor(max_workers=5) as ex:
        wins = {name: (out, rc) for name, out, rc in ex.map(run_one, jobs)}
    for case in [c for c in D7F_CASES if not D7_REPRESENTATIVE or c["name"] == "d7f-buy"]:   # extension D7o
        name = case["name"]
        info, a, dos_out, rc_dos = infos[name]
        e = info["end"]
        rows = [d.get("row") for d in adapt_log(dos_out)
                if d["kind"] == "decide" and int(d.get("virtual_us", "0")) >= case.get("from", D7F_KEY) * 1000]
        want = case["rows"]
        rows_ok = len(rows) == len(want) and all(g == w or (w.endswith("*") and (g or "").startswith(w[:-1]))
                                                 for g, w in zip(rows, want))
        counts = (int(e.get("starts", -1)), int(e.get("releases", -1)), int(e.get("done", -1)))
        pend_ok = all(w < 0 or g == w for g, w in zip(counts, case["pend"]))
        report(rows_ok and pend_ok and len(info["clicks"]) == case["nclicks"] and
               all(e.get(k) == "0" for k in ("refused", "cancel_action", "cancel_timeout", "cancel_state",
                                             "cancel_overflow")) and
               all(0 <= w <= PEND_LIMIT_US for w in info["wait"]),
               "%s: %s; decided by %s; pending starts %d releases %d done %d; clicks %s" % (
                   name, case["what"], " ".join(r or "-" for r in rows) or "(none)", counts[0], counts[1], counts[2],
                   info["clicks"]))
        if name not in wins:
            continue
        win_out, rc_win = wins[name]
        b = trace(win_out)
        diff = first_difference(a, b) if a is not None and b is not None else "no trace"
        report(diff is None and rc_dos == rc_win and a is not None and len(a["coreinput"]) > 0,
               "%s equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
                   name, len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
                   "" if diff is None else ": first difference " + diff))
        dr = diag_line(dos_out, "rdlg")
        # extension D7g2: S3's instant advice notes (dialog 135) are pdos_rdlg's dialogs too (created and shown, `notes`)
        dn = {k: v - (dr.get("notes", 0) if k in ("creates", "shows") else 0) for k, v in dr.items()}
        report(dr.get("builds", 0) >= 1 and
               all(dn.get(k) == v for k, v in case["diag"].items()),
               "%s: presentation-diag `rdlg` %s" % (name, " ".join("%s %d" % kv for kv in sorted(dr.items()))))
        lo, hi = case["span"]
        shows = [s for s in d7a_shows(dos_out) if lo * 1000 <= s[0] < hi * 1000]
        report(len(shows) > 0 and all((w, h) == case["frame"] for _u, w, h in shows),
               "%s: the DOS profile shows the %dx%d frame while the box is open (%d shows)" % (
                   name, case["frame"][0], case["frame"][1], len(shows)))
# ---- end of extension D7f ----

# ---- extension D7h (docs/verify/BRIEF-d7.md unit D7h; I-pedia; pdos_scn_pedia.h) -----------------------------------
# CAE3540B.SAV loaded through the DOS title box (D_LOAD; the Windows form D_LOAD_W), the DOS CIVILOPEDIA box opened
# by Alt+C, m highlights its Military Units row (R:1D05:03FD) and Return chooses it (a click on the Windows item 604):
# ShowCivilopediaSection(3), the DOS units index on the N canvas (O8:0066).  A press on its first entry (the N point
# (20, 18): column 0, row 0) is I-pedia/index-press: the core's list item of the same (category, item), selected by a
# click in the list box (or none when it is already the selection), then Return at LB_SEL k; the entry's page A shows
# (ShowPediaEntry; the save's game option 40h) and Space ends it, page B follows and Space ends it too
# (I-pedia/page-key: Space passed while the page's OK 101 has the focus, else Return).  The Windows form replays the
# DOS run's posted menu input, clicks where the DOS run gave the list box, presses Return at the pick's last release
# sync, and on each page the user's Space where the DOS run passed it, else Return at the key's instant.
D7H_MS = 37000
D7H_SAVE = "PEDIA.SAV"
D7H_MENU = 28000                            # Alt+C (the CIVILOPEDIA menu), then m at +500
D7H_CHOOSE = 29000                          # Return on the DOS box's highlighted Military Units row
D7H_PRESS = 31000                           # a press on the index's first entry
D7H_ENTRY = (20, 18)                        # its N point (O8:0426..0459: column 0, row 0)
D7H_PAGE = 34000                            # Space on the entry's page A (the save's game option 40h is set)
D7H_PAGE_B = 35500                          # Space on its page B (the core's second wait, 1068:1B6C)
D7H_KEYS = {"Alt": ("hkey down 12 38 alt", "hkey up 12 38"), "C": ("hkey down 43 2E alt ch 63", "hkey up 43 2E"),
            "m": ("hkey down 4D 32 ch 6D", "hkey up 4D 32")}
D7H_ACTS = [D7H_MENU, D7H_MENU + 50, D7H_MENU + 100, D7H_MENU + 150, D7H_MENU + 500, D7H_MENU + 550, D7H_CHOOSE,
            D7H_CHOOSE + 50]                # the DOS form's menu actions (f6_replay's times)


def d7h_menu():
    """the DOS CIVILOPEDIA box's Military Units: Alt held around C, m, Return"""
    return ([("at", D7H_MENU, D7H_KEYS["Alt"][0]), ("at", D7H_MENU + 50, D7H_KEYS["C"][0]),
             ("at", D7H_MENU + 100, D7H_KEYS["C"][1]), ("at", D7H_MENU + 150, D7H_KEYS["Alt"][1]),
             ("at", D7H_MENU + 500, D7H_KEYS["m"][0]), ("at", D7H_MENU + 550, D7H_KEYS["m"][1])] +
            d_key(D7H_CHOOSE, "Return"))


def d7h_passed(tr, t, vk):
    """the DOS run passed the user's key vk itself at the action's millisecond t (a key down at t)"""
    w = [l.split() for l in (tr or {}).get("coreinput", [])]
    return any(len(x) >= 7 and x[4] == "0100" and x[6] == vk and t * 1000 <= int(x[2]) < (t + 50) * 1000 for x in w)


def d7h_runs(variant, report):
    """extension D7h: an index entry (I-pedia/index-press) and the page keys (I-pedia/page-key) against their Windows
    forms; the index, the pick, the page and the N frame in the DOS-form run"""
    WORK.mkdir(parents=True, exist_ok=True)
    save = WORK / D7H_SAVE
    shutil.copyfile(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save)
    opts = ["--graphics", "dos", "--presented", "1", "--seed-file", "%s=%s" % (save, D7H_SAVE),
            "--file-answer", D7H_SAVE]
    path = WORK / "d7h-pedia-dos.hostinput"
    d_write(path, D_LOAD + d7h_menu() + d_press(D7H_PRESS, *D7H_ENTRY) + d_key(D7H_PAGE, "Space") +
            d_key(D7H_PAGE_B, "Space"),
            "d7h-pedia: Civilopedia > Military Units in the DOS profile, the first entry, its pages ended by Space")
    dos_out, rc_dos = execute(variant, "d7h-pedia-dos", path, D7H_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None and r.startswith("I-pedia/")]
    e = info["end"]
    picks = d7l_downs(a, D7H_PRESS)               # the list box's click (none when the item is already selected)
    report(rows == ["I-pedia/index-press", "I-pedia/page-key", "I-pedia/page-key"] and len(picks) <= 1 and
           len(info["rel"]) >= 1 and
           all(e.get(k) == "0" for k in ("refused", "cancel_action", "cancel_timeout", "cancel_state",
                                         "cancel_overflow")) and
           all(0 <= w <= PEND_LIMIT_US for w in info["wait"]),
           "d7h-pedia: the DOS-form press and Space decided by %s; the list box's clicks %s, the pick's releases %s" % (
               " ".join(rows) or "(no I-pedia row)", picks, info["rel"]))
    win_rows = D_LOAD_W + f6_replay(a, D7H_ACTS, D7H_PRESS)
    if picks:
        win_rows += win_click(D7H_PRESS, *picks[0])
    if info["rel"]:
        win_rows += d_pair("sync", info["rel"][-1], "Return")   # the pick's Return at LB_SEL (its last release)
    passed = [t for t in (D7H_PAGE, D7H_PAGE_B) if d7h_passed(a, t, "0020")]
    for t in (D7H_PAGE, D7H_PAGE_B):          # the pages': the user's Space where it was passed, else Return
        win_rows += d_key(t, "Space") if t in passed else d_pair("at", t, "Return")
    win_path = WORK / "d7h-pedia-win.hostinput"
    d_write(win_path, win_rows, "d7h-pedia: Civilopedia > Military Units in the Windows profile, the click where the "
            "DOS run gave it, Return at its release and on the pages")
    win_opts = ["--graphics", "windows"] + opts[2:]
    win_out, rc_win = execute(variant, "d7h-pedia-win", win_path, D7H_MS, win_opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win and a is not None and len(a["coreinput"]) > 0,
           "d7h-pedia equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    dr = diag_line(dos_out, "pedia")
    report(dr.get("indexes") == 2 and dr.get("pages") == 1 and dr.get("pages_a") == 1 and dr.get("pages_b") == 1 and
           dr.get("picks") == 1 and dr.get("pick_none") == 0 and dr.get("passes") == len(passed) and
           dr.get("exits") == 0 and dr.get("unread") == 0 and dr.get("pic_missing") == 0,
           "d7h-pedia: presentation-diag `pedia` %s (Space passed at %s)" % (
               " ".join("%s %d" % kv for kv in sorted(dr.items())), passed or "none"))
    st = d7a_steps(dos_out)
    ix = [x for x in st if x[1] == "pedia_index"]
    pk = [x for x in st if x[1] == "pedia_pick"]
    pg = [x for x in st if x[1] == "pedia_page"]
    report(len(ix) == 2 and ix[0][3] == "O8:0066" and ix[0][4] == 2 and len(pk) == 1 and pk[0][2] >= D7H_PRESS * 1000
           and len(pg) >= 1 and all(x[4] // 100 == 2 for x in pg) and pg[0][2] > pk[0][2],
           "d7h-pedia: timeline.log pedia_index %s, pedia_pick %s, pedia_page %s" % (
               [(x[2], x[4]) for x in ix], [(x[2], x[4]) for x in pk], [(x[2], x[4]) for x in pg]))
    shows = d7a_shows(dos_out)
    during = [x for x in shows if ix and ix[0][2] < x[0] <= D7H_MS * 1000]
    report(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during),
           "d7h-pedia: the DOS profile shows the 320x200 N frame from the index on (%d shows)" % len(during))
# ---- end of extension D7h ----


# ---- extension D7g (docs/verify/BRIEF-d7.md unit D7g; I-menu/advice; pdos_reskin.h pdos_r_advice_*) ---------------
# The recommendation (CompleteResearch's ShowTextDialog 1170:286F, dialog 136) is DOS's box that does not wait: the
# presentation posts the core's Windows dismissal (Return, pressed and released at one sync) once its MenuZ waits, with
# the DOS graphics visible, and holds its picture under the research choice (dialog 145) until that choice returns.
# The Windows form presses Return at the instant the DOS run's dismissal was posted (the first sync at or after that
# millisecond: equal core inputs).
D7G_SAVE = "CHIEF.SAV"
D7G_EDIT = [("aliveCivsMask", 187), ("civResearchProgress[1]", 0x4000), ("difficultyLevel", 0),
            ("gameOptions", "|=1")]
D7G_MS = 46000
D7G_UNITS = (28000, 29000, 30000, 31000)    # turn 23's four units: Space each
D7G_DISC = (32000, 33000)                   # Space on the discovery (dialog 146) and once more
D7G_PAGE = 34000                            # Return on the advance's page (dialog 130): the recommendation follows
D7G_CHOICE = 40000                          # Return on the research choice: its first advance
D7G_SWITCH = 36000                          # the chord: to the other graphics
D7G_BACK = 38000                            # d7g-flip: and back
# extension D7h: the advance's page (ShowCivilopediaEntry from the discovery) is the DOS page: its two waits (page A,
# page B; the save's option 40h) are I-pedia/page-key, Space on the focused OK and Return passed as before
# extension D7i: the Space at 32 s is the DOS discovery's (I-wait, pdos_scn_news.h)
D7G_ROWS = ["I-play/key"] * 4 + ["I-wait/key"] + ["I-pedia/page-key"] * 2 + ["I-menu/return-escape"]


def d7g_keys(choice="Return"):
    """the user's keys: the units, the discovery, the page and the research choice's key (None: none)"""
    rows = []
    for t in D7G_UNITS + D7G_DISC:
        rows += d_key(t, "Space")
    return rows + d_key(D7G_PAGE, "Return") + (d_key(D7G_CHOICE, choice) if choice else [])


def d7g_posted(tr):
    """the virtual_us of the posted dismissals: a key down 0Dh and its key up at one instant (a user's release comes
    later)"""
    w = [l.split() for l in (tr or {}).get("coreinput", [])]
    return [int(a[2]) for a, b in zip(w, w[1:])
            if len(a) >= 7 and len(b) >= 7 and a[4] == "0100" and a[6] == "000D" and b[4] == "0101" and
            b[6] == "000D" and a[2] == b[2]]


def d7g_runs(variant, report):
    """extension D7g: the recommendation's dismissal (I-menu/advice) against its Windows form; the switches"""
    WORK.mkdir(parents=True, exist_ok=True)
    save = WORK / D7G_SAVE
    saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, D7G_EDIT)
    seed = ["--presented", "1", "--seed-file", "%s=%s" % (save, D7G_SAVE), "--file-answer", D7G_SAVE]
    firsts = {"d7g-dos": ("dos", D_LOAD + d7g_keys()),
              "d7g-flip": ("dos", D_LOAD + d7g_keys() + d_chord(D7G_SWITCH) + d_chord(D7G_BACK)),
              "d7g-switch": ("windows", D_LOAD_W + d7g_keys() + d_chord(D7G_SWITCH)),
              "d7g-esc": ("dos", D_LOAD + d7g_keys("Escape"))}

    def run_one(job):
        name, graphics, rows = job
        path = WORK / ("%s.hostinput" % name)
        d_write(path, rows, name + " (extension D7g)")
        out, rc = execute(variant, name, path, D7G_MS, ["--graphics", graphics] + seed)
        return name, out, rc

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
        res = {name: (out, rc) for name, out, rc in ex.map(run_one, [(n, g, r) for n, (g, r) in firsts.items()])}
    jobs = []
    traces = {}
    esc_info = None
    for name in ("d7g-dos", "d7g-switch", "d7g-esc"):
        out, rc = res[name]
        tr = trace(out)
        traces[name] = tr
        lo = D7G_SWITCH * 1000 if name == "d7g-switch" else D7G_PAGE * 1000
        posted = [u for u in d7g_posted(tr) if u < D7G_CHOICE * 1000]
        report(len(posted) == 1 and lo <= posted[0],
               "%s: one dismissal posted (Return pressed and released at one instant) after %d ms: %s" % (
                   name, lo // 1000, posted))
        if not posted:
            continue
        rows = D_LOAD_W + d7g_keys(None if name == "d7g-esc" else "Return") + d_pair("at", posted[0] // 1000,
                                                                                     "Return")
        if name == "d7g-esc":
            esc_info = d_info(out, tr)
            if not esc_info["rel"] or not esc_info["clicks"]:
                report(False, "d7g-esc: the DOS-form run produced no click and release sync (decisions %s)" % (
                    " ".join(r or "-" for r in esc_info["rows"][-4:])))
                continue
            ret = d_pair("sync", esc_info["rel"][-1], "Return")
            rows += d_click_at(esc_info, D7G_CHOICE) + ret
            jobs.append(("d7g-esc-ret", "dos", D_LOAD + d7g_keys(None) + ret))
        jobs.append((name + "-win", "windows", rows))
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
        res.update({name: (out, rc) for name, out, rc in ex.map(run_one, jobs)})
    for name in ("d7g-dos", "d7g-flip", "d7g-switch", "d7g-esc"):
        out, rc = res[name]
        dg = diag_line(out, "preskin")
        adv = tuple(dg.get(k, -9) for k in ("adv_shown", "adv_posted", "adv_held", "adv_ended"))
        report(adv == (1, 1, 1, 1) and dg.get("abox_pair") == 16,
               "%s: presentation-diag adv_shown %d adv_posted %d adv_held %d adv_ended %d abox_pair %d (the "
               "recommendation shown, dismissed once, its picture held to the research choice's return)" % (
                   (name,) + adv + (dg.get("abox_pair", -9),)))
        # extension D7g2 (the user's direction of 2026-10-18 10:57): the research choice centred on its Windows
        # window, clamped; the held recommendation beside it, both whole on the canvas; extension D7g3 (the user's
        # direction of 2026-10-18 about 23:20 UTC): the held recommendation's left and bottom on the Status window's,
        # its width the Status window's (2x: an odd width leaves one pixel)
        d2 = diag_line(out, "preskin2")
        rb = tuple(dg.get(k, -1) for k in ("abox_ax", "abox_ay", "abox_w", "abox_hh"))
        wn = tuple(dg.get(k, -1) for k in ("abox_win_l", "abox_win_t", "abox_win_r", "abox_win_b"))
        hb = tuple(d2.get(k, -1) for k in ("held_ax", "held_ay", "held_w", "held_h"))
        cw, ch = d2.get("abox_cw", 640), d2.get("abox_ch", 480)
        want = (max(0, min((wn[0] + wn[2]) // 2 - rb[2] // 2, cw - rb[2])),
                max(0, min((wn[1] + wn[3]) // 2 - rb[3] // 2, ch - rb[3])))
        apart = (hb[0] + hb[2] <= rb[0] or rb[0] + rb[2] <= hb[0] or hb[1] + hb[3] <= rb[1] or
                 rb[1] + rb[3] <= hb[1])
        st = tuple(d2.get(k, -1) for k in ("st_l", "st_t", "st_r", "st_b"))
        at_st = (st[2] > st[0] and hb[0] == st[0] and hb[1] + hb[3] == min(st[3], ch) and
                 hb[2] == (st[2] - st[0]) // 2 * 2)
        report(rc == 0 and rb[2] > 0 and hb[2] > 0 and hb[3] > 0 and (rb[0], rb[1]) == want and apart and at_st and
               hb[0] >= 0 and hb[1] >= 0 and hb[0] + hb[2] <= cw and hb[1] + hb[3] <= ch,
               "%s: the research choice at A (%d, %d), %d x %d, centred on its Windows window %d,%d..%d,%d (expected "
               "(%d, %d)); the held recommendation at (%d, %d), %d x %d, beside it (%s), on the Status window "
               "%d,%d..%d,%d's left and bottom at its width (%s)" % (
                   (name,) + rb + wn + want + hb + ("apart" if apart else "overlapping",) + st +
                   ("yes" if at_st else "no",)))
        if name != "d7g-switch":
            info = d_info(out, trace(out))
            rows = [d.get("row") for d in adapt_log(out)
                    if d["kind"] == "decide" and int(d.get("virtual_us", "0")) >= D7G_UNITS[0] * 1000]
            want = D7G_ROWS[:-1] + ["I-menu/escape-row"] if name == "d7g-esc" else D7G_ROWS
            e = info["end"]
            report(rows == want and len(info["clicks"]) == (1 if name == "d7g-esc" else 0) and
                   all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
                   "%s: decided by %s; clicks %s" % (name, " ".join(r or "-" for r in rows) or "(none)",
                                                     info["clicks"]))
    for name, pair in (("d7g-dos", "d7g-dos-win"), ("d7g-flip", "d7g-dos-win"), ("d7g-switch", "d7g-switch-win"),
                       ("d7g-esc", "d7g-esc-win")):
        if pair not in res:
            report(False, "%s: no Windows-form pair (no dismissal posted)" % name)
            continue
        out, rc = res[name]
        wout, wrc = res[pair]
        a = trace(out)
        b = trace(wout)
        diff = first_difference(a, b) if a is not None and b is not None else "no trace"
        report(diff is None and rc == wrc and a is not None and len(a["coreinput"]) > 0,
               "%s equals its Windows-form pair %s (coreinput %d, frames %d; exit %d, %d)%s" % (
                   name, pair, len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc, wrc,
                   "" if diff is None else ": first difference " + diff))
    ga = snap_globals(res["d7g-esc"][0], traces["d7g-esc"])
    gr = snap_globals(res["d7g-esc-ret"][0], trace(res["d7g-esc-ret"][0])) if "d7g-esc-ret" in res else None
    other = (sorted(k for k in set(ga) | set(gr) if k not in F6_INPUT_GLOBALS and ga.get(k) != gr.get(k))
             if ga and gr else None)
    report(other == [],
           "d7g-esc: at the end the game's memory equals d7g-esc-ret's (Return on the opening row) in %s globals but "
           "the input's own record (%s)%s" % (
               len(ga) - len(F6_INPUT_GLOBALS) if ga else "no", ", ".join(F6_INPUT_GLOBALS),
               "" if other == [] else ": differs in " + (" ".join(other[:8]) if other else "no snapshot")))
    wdg = diag_line(res["d7g-dos-win"][0], "preskin") if "d7g-dos-win" in res else {}
    report(wdg.get("adv_shown") == 1 and wdg.get("adv_posted") == 0 and wdg.get("adv_held") == 0,
           "d7g-dos-win: with the Windows graphics no dismissal (adv_shown %d adv_posted %d adv_held %d)" % (
               wdg.get("adv_shown", -9), wdg.get("adv_posted", -9), wdg.get("adv_held", -9)))
    buy = BUILD / "harness" / variant / "adapt" / "d7f-buy-dos"
    bdg = diag_line(buy, "preskin")
    report(bdg.get("adv_shown") == 0 and bdg.get("adv_posted") == 0,
           "d7f-buy's DOS run (the buy question, another dialog-136 box): adv_shown %d adv_posted %d" % (
               bdg.get("adv_shown", -9), bdg.get("adv_posted", -9)))
# ---- end of extension D7g ----


# ---- extension D7n (docs/verify/BRIEF-d7.md unit D7n; I-report; pdos_scn_end.h, pdos_aplay.h) ------------------------
# The conqueror ending's leaders: D7m's save edit with the replay log's two type-0Dh events (the log at image 8B4Ch,
# misc.md section 3; each event (0Dh << 4) + turn >> 8, turn, victim, destroyer: offsets 8B72h..8B75h and
# 8B88h..8B8Bh) given the human (1) as the destroyer and the second the victim 3, so PlayReplay's mode 4 calls
# ShowConqueredCivLeader 1180:17E9 twice (1180:0D27..0D4F).  The keys are D7m's to the palace's end and the map's Space
# at 41.5 s (the ending opens at 41.5 s), then Space at 60 s on the ending's own wait (its leaders end at 59 s).
# The nuclear explosion: the human's unit 0 (the save's first unit to move) made a Nuclear (type 25) at (61, 12) with
# 48 move thirds, beside the city at (60, 12) and its defender; the keypad's 4 attacks (ResolveCombat 1050:0DB2,
# NuclearStrike 1050:13AF, AnimateNuclearExplosion 11B8:0C3D at 27.5 s, 139 frames to 43 s), Return at 44 s takes the
# message after it.
D7N_CONQ_MS = 61500
D7N_CONQ_SAVE = "CONQUEST.SAV"
D7N_CONQ_EDITS = [("aliveCivsMask", 3), ("byte[0x8B75]", 1), ("byte[0x8B8A]", 3), ("byte[0x8B8B]", 1)]
D7N_CHORD = 39500                           # after the palace's return (its fade ends at 38.93 s)
D7N_PRE = [(32500, "Return"), (34500, "1"), (36500, "1"), (38500, "Space"), (41500, "Space")]
D7N_END = 60000                             # Space: the conqueror ending's wait (after the second leader)
D7N_PORTRAITS = [13, 11]                    # LEADER_PORTRAIT of the victims' tribes (6, then 3)
D7N_PLACES = [0, 6]                         # O9:1254..1299: the trophies' places
D7N_DISSOLVE = 219                          # G#10(1, 1Eh): ceil(64,000 / (8,800 / 30)) frames (M10)
D7N_NUKE_MS = 45500
D7N_NUKE_SAVE = "NUKE.SAV"
D7N_NUKE_EDITS = [("byte[%d]" % saveedit.unit_offset(1, 0, 0), 0), ("byte[%d]" % saveedit.unit_offset(1, 0, 1), 61),
                  ("byte[%d]" % saveedit.unit_offset(1, 0, 2), 12), ("byte[%d]" % saveedit.unit_offset(1, 0, 3), 25),
                  ("byte[%d]" % saveedit.unit_offset(1, 0, 4), 48)]
D7N_KP4 = ("hkey down 64 4B ch 34", "hkey up 64 4B")   # the keypad's 4 (NumLock on: VK_NUMPAD4 and '4')
D7N_ATTACK = 27500
D7N_MESSAGE = 44000                         # Return: the message after the explosion (ShowTextDialog)
D7N_NUKE_FRAMES = 139                       # the core's frames with g_gameOptions & 10h (11B8:0DE8)


def d7n_pdos_rows(out):
    """presentation-diag.log's pdos_rows counters as {(row, counter): n}"""
    path = out / "presentation-diag.log"
    for l in path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []:
        w = l.split()
        if w and w[0] == "pdos_rows":
            got = {}
            for k in range(1, len(w) - 1, 2):
                row, _dot, name = w[k][1:].partition(".")
                got[(int(row), name)] = int(w[k + 1])
            return got
    return None


def d7n_conq_rows(dos):
    rows = list(D_LOAD_W)
    for t in D7M_SPACES:
        rows += d7m_key(t, "Space")
    for t, k in D7N_PRE:
        rows += d7m_key(t, k)
    if dos:
        rows += d_chord(D7N_CHORD)
    return rows + d7m_key(D7N_END, "Space")


def d7n_runs(variant, report):
    """extension D7n: the conqueror ending with two conquered leaders (I-report) and the nuclear explosion, each in the
    DOS profile against its Windows form; the steps, the frames and the diag lines in the DOS-form runs"""
    WORK.mkdir(parents=True, exist_ok=True)
    save = WORK / D7N_CONQ_SAVE
    saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, D7N_CONQ_EDITS)
    opts = ["--graphics", "windows", "--presented", "1", "--seed-file", "%s=%s" % (save, D7N_CONQ_SAVE),
            "--file-answer", D7N_CONQ_SAVE]
    path = WORK / "d7n-conq-dos.hostinput"
    d_write(path, d7n_conq_rows(True), "d7n-conq: the conqueror ending's leaders, the DOS profile from 39.5 s")
    dos_out, rc_dos = execute(variant, "d7n-conq-dos", path, D7N_CONQ_MS, opts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [r for r in info["rows"] if r is not None]
    e = info["end"]
    report(rc_dos == 0 and "I-report/key" in rows and not info["clicks"] and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7n-conq: the DOS-form actions decided by %s (the ending's wait: I-report/key)" % (" ".join(rows) or
                                                                                               "(no row)"))
    win_path = WORK / "d7n-conq-win.hostinput"
    d_write(win_path, d7n_conq_rows(False), "d7n-conq: the conqueror ending's leaders in the Windows profile")
    win_out, rc_win = execute(variant, "d7n-conq-win", win_path, D7N_CONQ_MS, opts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7n-conq equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    st = d7a_steps(dos_out)

    def ops(op, seq=None):
        return [x for x in st if x[1] == op and (seq is None or x[0] == seq)]
    rep_ = [x for x in ops("report", D7A_SEQ_INTRO) if x[4] == 114]
    leaders, heads, trophies = ops("conq_leader"), ops("conq_head"), ops("conq_trophy")
    texts, dissolves, shown = ops("conq_text"), ops("conq_dissolve"), ops("conq_shown")
    fades = [x for x in ops("fade") if x[3] in ("O9:1079", "O9:124C")]
    final = ops("conq_final", D7A_SEQ_INTRO)
    ends = [x for x in ops("report_end", D7A_SEQ_INTRO) if rep_ and x[2] >= rep_[0][2]]
    rets = [x for x in ops("return", D7J_SEQ_FADE) if ends and x[2] >= ends[0][2]]
    ok = (len(rep_) == 1 and rep_[0][3] == "O9:0DDE" and rep_[0][2] >= D7N_CHORD * 1000 and
          [x[4] for x in leaders] == D7N_PORTRAITS and all(x[3] == "O9:0F79" for x in leaders) and
          len(heads) == 2 and all(h[2] - l[2] == d7j_frame_us(30) for l, h in zip(leaders, heads)) and
          [(x[3], x[4]) for x in fades] == [("O9:1079", 5), ("O9:124C", 8)] * 2 and
          [x[4] for x in trophies] == D7N_PLACES and
          all(tr[2] - l[2] == d7j_frame_us(30 + 48) for l, tr in zip(leaders, trophies)) and len(texts) == 2 and
          len(dissolves) == 2 and len(shown) == 2 and all(x[4] == 0x1E for x in dissolves) and
          len(final) == 1 and final[0][4] == 2 and final[0][2] > shown[-1][2] and
          len(ends) >= 1 and ends[0][4] == 1 and ends[0][2] >= D7N_END * 1000 and
          len(rets) >= 1 and rets[0][3] == "R:0238:1B44")
    report(ok, "d7n-conq: timeline.log report %s; conq_leader %s; fades %s; conq_trophy %s; conq_dissolve %s; "
           "conq_shown %s; conq_final %s; report_end %s; return %s" % (
               [(x[3], x[2]) for x in rep_], [(x[4], x[2]) for x in leaders], [(x[3], x[4]) for x in fades],
               [x[4] for x in trophies], [x[2] for x in dissolves], [x[2] for x in shown],
               [(x[4], x[2]) for x in final], [(x[4], x[2]) for x in ends[:1]], [x[3] for x in rets[:1]]))
    gap = [s[2] - d[2] for d, s in zip(dissolves, shown)]
    report(len(gap) == 2 and all(d7j_frame_us(D7N_DISSOLVE - 1) <= g <= d7j_frame_us(D7N_DISSOLVE) for g in gap),
           "d7n-conq: each dissolve shown whole after %s us (G#10(1, 1Eh): %d frames from the frame of the core's "
           "whole background)" % (gap, D7N_DISSOLVE))
    shows = d7a_shows(dos_out)
    during = [x for x in shows if rep_ and ends and rep_[0][2] < x[0] < ends[0][2]]
    report(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during),
           "d7n-conq: the DOS profile shows the 320x200 N frame while the ending shows (%d shows)" % len(during))
    dr = diag_line(dos_out, "report")
    report(dr.get("conquests") == 1 and dr.get("conq_leaders") == 2 and dr.get("conq_trophies") == 2 and
           dr.get("conq_texts") == 2 and dr.get("conq_dissolves") == 2 and dr.get("conq_finals") == 1 and
           dr.get("conq_portrait_differs") == 0 and dr.get("conq_trophy_differs") == 0 and
           dr.get("conq_pic_missing") == 0 and dr.get("conq_unread") == 0,
           "d7n-conq: presentation-diag `report` %s" % " ".join(
               "%s %d" % kv for kv in sorted(dr.items()) if kv[0].startswith("conq")))
    pr = d7n_pdos_rows(dos_out)
    report(pr is not None and not any(r == 114 for r, _c in pr),
           "d7n-conq: no row 114 counter in pdos_rows (%s)" % (pr if pr is not None else "no line"))

    if D7_REPRESENTATIVE:
        return                       # extension D7o (decision 13): d7n-conq represents D7n's family
    # the nuclear explosion
    nsave = WORK / D7N_NUKE_SAVE
    saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", nsave, D7N_NUKE_EDITS)
    nopts = ["--presented", "1", "--seed-file", "%s=%s" % (nsave, D7N_NUKE_SAVE), "--file-answer", D7N_NUKE_SAVE]
    keys = [("at", D7N_ATTACK, D7N_KP4[0]), ("at", D7N_ATTACK + 50, D7N_KP4[1])] + d_key(D7N_MESSAGE, "Return")
    path = WORK / "d7n-nuke-dos.hostinput"
    d_write(path, D_LOAD + keys, "d7n-nuke: the nuclear attack in the DOS profile")
    dos_out, rc_dos = execute(variant, "d7n-nuke-dos", path, D7N_NUKE_MS, ["--graphics", "dos"] + nopts)
    a = trace(dos_out)
    info = d_info(dos_out, a)
    e = info["end"]
    report(rc_dos == 0 and not info["clicks"] and
           all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
           "d7n-nuke: the DOS-form actions decided by %s" % (" ".join(r for r in info["rows"] if r) or "(no row)"))
    win_path = WORK / "d7n-nuke-win.hostinput"
    d_write(win_path, D_LOAD_W + keys, "d7n-nuke: the nuclear attack in the Windows profile")
    win_out, rc_win = execute(variant, "d7n-nuke-win", win_path, D7N_NUKE_MS, ["--graphics", "windows"] + nopts)
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win,
           "d7n-nuke equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    ap = diag_line(dos_out, "aplay")
    report(ap.get("nukes") == 1 and ap.get("nuke_frames") == D7N_NUKE_FRAMES and ap.get("nuke_palettes") == 1 and
           ap.get("nuke_returns") == 1 and ap.get("nuke_pic_missing") == 0 and ap.get("nuke_unread") == 0,
           "d7n-nuke: presentation-diag `aplay` %s" % " ".join(
               "%s %d" % kv for kv in sorted(ap.items()) if kv[0].startswith("nuke")))
    st = d7a_steps(dos_out)
    rets = [x for x in st if x[0] == D7J_SEQ_FADE and x[1] == "return" and x[3] == "R:0238:1BEB"]
    fend = [x for x in st if x[0] == D7J_SEQ_FADE and x[1] == "return_fade_end"]
    report(len(rets) == 1 and rets[0][4] == 2 and rets[0][2] > D7N_ATTACK * 1000 and
           any(f[2] == rets[0][2] + d7j_frame_us(D7J_FADE) and f[4] == D7J_FADE for f in fend),
           "d7n-nuke: timeline.log's return R:0238:1BEB %s and its fade's end %s" % (
               [(x[4], x[2]) for x in rets], [(x[4], x[2]) for x in fend]))
    pr = d7n_pdos_rows(dos_out)
    pd = diag_line(dos_out, "pdos")
    report(pr is not None and not any(r == 110 for r, _c in pr) and pd.get("unexplained") == 0,
           "d7n-nuke: no row 110 counter in pdos_rows (%s), pdos unexplained %s" % (
               pr if pr is not None else "no line", pd.get("unexplained")))
    shows = [x for x in d7a_shows(dos_out) if D7N_ATTACK * 1000 < x[0] < (rets[0][2] if rets else 0)]
    report(len(shows) > 0 and all((w, h) != (320, 200) for _u, w, h in shows),
           "d7n-nuke: the DOS profile shows the A frame during the explosion (%d shows)" % len(shows))
# ---- end of extension D7n ----

# ---- extension D7g2 (docs/verify/BRIEF-d7.md unit D7g2; I-wait/note-*; pdos_rdlg.h's notes, pdos_reskin.h's sale) --
# The notes (rows 13, 117, 118): an edited copy of build/gamedata's CAE3540B.SAV (aliveCivsMask 187: civ 2 out, no
# audience) loaded from the title; turn 23's first unit (a Militia) takes 'i' at D7G2_NOTE_T, which the core answers
# with an error note (ShowErrorNote, dialog 135: Settlers only).  The DOS run's key, press or Return closes it as DOS's
# R:1459:0918 does (any key or button): Return passed as typed (I-wait/note-return), another key or a left press posted
# as Return, pressed and released at its instant, its release consumed (I-wait/note-key, I-wait/note-press).  The
# Windows form presses Return at that instant.
# The government menu (row 115): the same save with the human's government Anarchy and its deferral bit clear
# (byte[0x0714] 0, byte[0x0832] bit 2 clear), so turn 24's start (turn & 3 == 0) calls SetGovernment(1, 1) after the
# four units' Spaces: its menu (dialog 136; DOS's (100, 64), R:1517:04A1) on the A canvas, centred on its Windows
# window (the user's direction of 2026-10-18 10:57); a click on a row of its
# DOS box (I-menu/press, I-menu/release: the core's item control clicked at the release, Return at the release sync)
# against its Windows form.
# The sale question (row 97's box, ShowTextDialog 1030:628C): S3's Rome, the DOS city screen from D6D_SWITCH_MS; a
# press on the improvement list's first row (the Palace, R:0D12:5719) gives the core's list click; the question shows
# DOS's text (PDOS_R_PAIR_SALE) at DOS's (128, 80) on N (preskin2's nbox_*); S3's Return chooses No. against its
# Windows form (the click the DOS run gave the core, at the press's time).
D7G2_NOTE_SAVE = "NOTE.SAV"
D7G2_GOV_SAVE = "GOV.SAV"
D7G2_NOTE_EDIT = [("aliveCivsMask", 187)]
D7G2_GOV_EDIT = [("aliveCivsMask", 187), ("byte[0x0714]", 0), ("byte[0x0832]", "&=0xFB")]
D7G2_NOTE_T = 28000                          # 'i': the error note opens at about 28,002 ms
D7G2_CLOSE_T = 29000                         # the note's key, press or Return
D7G2_NOTE_MS = 30500
D7G2_NOTE_POINT = (320, 300)                 # a left press on the A frame (the map), off any element
D7G2_I = ("hkey down 49 17 ch 69", "hkey up 49 17")
D7G2_GOV_UNITS = (28000, 29000, 30000, 31000)   # turn 23's four units: Space each; the menu at about 31,143 ms
D7G2_GOV_CLICK = 33000
D7G2_GOV_MS = 35000
D7G2_SALE_PRESS = 53000                      # on the DOS city screen (from 52,183 ms)
D7G2_SALE_POINT = (310, 5)                   # the improvement list's first row (R:0D12:5719: x >= 12Ch, row 0)
D7G2_SALE_MS = 56500
D7G2_SALE_X, D7G2_SALE_Y = 128, 80           # R:0D12:5828..5834: R:1D05:0018(text, 128, 80)
D6FSD_PLACE["d7g2-gov-cal"] = (None, 100, 64)   # R:1517:04A1's menu (d6fsd_place: its DOS place, the centring)


def d7g2_note_keys(close):
    """the note's opening and the case's closing action (Return, X or a left press)"""
    rows = D_LOAD + [("at", D7G2_NOTE_T, D7G2_I[0]), ("at", D7G2_NOTE_T + 50, D7G2_I[1])]
    if close == "press":
        x, y = D7G2_NOTE_POINT
        return rows + [("at", D7G2_CLOSE_T, "hmouse ldown %d %d" % (x, y)),
                       ("at", D7G2_CLOSE_T + 100, "hmouse lup %d %d" % (x, y))]
    return rows + d_key(D7G2_CLOSE_T, close)


def d7g2_note_win(close, sync):
    """the Windows form: the user's Return, or Return pressed and released at the sync of the DOS run's decision"""
    rows = D_LOAD_W + [("at", D7G2_NOTE_T, D7G2_I[0]), ("at", D7G2_NOTE_T + 50, D7G2_I[1])]
    return rows + (d_key(D7G2_CLOSE_T, "Return") if close == "Return" else d_pair("sync", sync, "Return"))


def d7g2_gov_keys(load):
    rows = list(load)
    for t in D7G2_GOV_UNITS:
        rows += d_key(t, "Space")
    return rows


def d7g2_runs(variant, lines, extra, report):
    """extension D7g2: the notes (I-wait/note-*), the government menu (I-menu) and the sale question against their
    Windows forms"""
    WORK.mkdir(parents=True, exist_ok=True)
    seeds = {}
    for name, edit in ((D7G2_NOTE_SAVE, D7G2_NOTE_EDIT), (D7G2_GOV_SAVE, D7G2_GOV_EDIT)):
        save = WORK / name
        saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, edit)
        seeds[name] = ["--presented", "1", "--seed-file", "%s=%s" % (save, name), "--file-answer", name]
    s3_rows = [("at", t, f) for t, f in lines if t < D7G2_SALE_MS]
    sx, sy = D7G2_SALE_POINT

    def run_one(job):
        name, graphics, rows, ms, opts = job
        path = WORK / ("%s.hostinput" % name)
        d_write(path, rows, name + " (extension D7g2)")
        out, rc = execute(variant, name, path, ms, (["--graphics", graphics] if graphics else []) + opts)
        return name, out, rc

    closes = {"d7g2-note-ret": "Return", "d7g2-note-key": "X", "d7g2-note-press": "press"}
    jobs = [(n, "dos", d7g2_note_keys(c), D7G2_NOTE_MS, seeds[D7G2_NOTE_SAVE]) for n, c in closes.items()]
    jobs.append(("d7g2-gov-cal", "dos", d7g2_gov_keys(D_LOAD), D7G2_GOV_MS, seeds[D7G2_GOV_SAVE]))
    jobs.append(("d7g2-sale-dos", None, s3_rows + d_chord(D6D_SWITCH_MS) + d_press(D7G2_SALE_PRESS, sx, sy),
                 D7G2_SALE_MS, extra + ["--presented", "1"]))
    with concurrent.futures.ThreadPoolExecutor(max_workers=5) as ex:
        res = {name: (out, rc) for name, out, rc in ex.map(run_one, jobs)}
    jobs = []
    want_rows = {"d7g2-note-ret": "I-wait/note-return", "d7g2-note-key": "I-wait/note-key",
                 "d7g2-note-press": "I-wait/note-press"}
    for name, close in closes.items():
        out, rc = res[name]
        tr = trace(out)
        posted = [u for u in d7g_posted(tr) if u >= D7G2_CLOSE_T * 1000]
        dec = [d for d in adapt_log(out)
               if d["kind"] == "decide" and int(d.get("virtual_us", "0")) >= D7G2_NOTE_T * 1000]
        rows = [d.get("row") for d in dec]
        sync = int(dec[-1].get("sync", "0")) if dec else 0
        dr = diag_line(out, "rdlg")
        e = d_info(out, tr)["end"]
        # the user's direction of 2026-10-18 10:57: the note's centre at its Windows window's centre (dialog 135's:
        # the core opens it centred across the canvas near the top), clamped inside the 640 x 480 canvas
        na = [dr.get("note_" + k, -1) for k in ("ax", "ay", "w", "h", "cx", "cy")]
        want_a = (max(0, min(na[4] - na[2] // 2, 640 - na[2])), max(0, min(na[5] - na[3] // 2, 480 - na[3])))
        report(rc == 0 and na[2] > 0 and na[3] > 0 and (na[0], na[1]) == want_a and abs(na[4] - 320) <= 16 and
               0 < na[5] < 240,
               "%s: the DOS note's A element at (%d, %d), %d x %d, centred on its Windows window's centre (%d, %d) "
               "(across the canvas's middle, in its upper half; the user's direction of 10:57; expected (%d, %d))" % (
                   name, na[0], na[1], na[2], na[3], na[4], na[5], want_a[0], want_a[1]))
        report(rc == 0 and rows == ["I-play/key", want_rows[name]] and dr.get("notes") == 1 and
               dr.get("note_paired") == 1 and (len(posted) == 0 if close == "Return" else len(posted) == 1) and
               all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
               "%s: the DOS error note (rdlg notes %s, note_paired %s) closed by %s, decided by %s; Return posted at "
               "%s" % (name, dr.get("notes"), dr.get("note_paired"), close, " ".join(r or "-" for r in rows) or
                       "(none)", posted or "-"))
        if close == "Return" or posted:
            jobs.append((name + "-win", "windows", d7g2_note_win(close, sync),
                         D7G2_NOTE_MS, seeds[D7G2_NOTE_SAVE]))
    cal_out, cal_rc = res["d7g2-gov-cal"]
    cal = {k: v[0] for k, v in preskin(cal_out).items() if v}
    d6fsd_place("d7g2-gov-cal", cal_out, report)
    gov_ok = all(k in cal for k in ("abox_ax", "abox_ay", "abox_x", "abox_h", "abox_first")) and \
        cal.get("abox_h", 0) > 0
    gov_row = 1 if cal.get("abox_rows", 0) >= 2 else 0
    if gov_ok:
        click = f6_click(D7G2_GOV_CLICK, f6_row(cal, "abox_", gov_row))
        jobs.append(("d7g2-gov-dos", "dos", d7g2_gov_keys(D_LOAD) + click, D7G2_GOV_MS, seeds[D7G2_GOV_SAVE]))
    else:
        report(False, "d7g2-gov-cal: no government menu box on A (preskin abox_* %s)" % cal)
    sale_out, sale_rc = res["d7g2-sale-dos"]
    sale_tr = trace(sale_out)
    sale_info = d_info(sale_out, sale_tr)
    if sale_info["clicks"]:
        jobs.append(("d7g2-sale-win", None, s3_rows + win_click(D7G2_SALE_PRESS, *sale_info["clicks"][0]),
                     D7G2_SALE_MS, extra + ["--presented", "1"]))
    with concurrent.futures.ThreadPoolExecutor(max_workers=5) as ex:
        res.update({name: (out, rc) for name, out, rc in ex.map(run_one, jobs)})
    if "d7g2-gov-dos" in res:
        out, rc = res["d7g2-gov-dos"]
        tr = trace(out)
        info = d_info(out, tr)
        rows = [r for r in info["rows"] if r is not None and r.startswith("I-menu/")]
        report(rc == 0 and rows == ["I-menu/press", "I-menu/release"] and len(info["clicks"]) == 1 and
               len(info["rel"]) == 1,
               "d7g2-gov-dos: a click on row %d of the DOS government menu decided by %s; clicks produced %s" % (
                   gov_row, " ".join(rows) or "-", info["clicks"]))
        if info["clicks"] and info["rel"]:
            jobs = [("d7g2-gov-win", "windows", d7g2_gov_keys(D_LOAD_W) + d_click_at(info, D7G2_GOV_CLICK + 50) +
                     d_pair("sync", info["rel"][0], "Return"), D7G2_GOV_MS, seeds[D7G2_GOV_SAVE])]
            with concurrent.futures.ThreadPoolExecutor(max_workers=1) as ex:
                res.update({name: (o, c) for name, o, c in ex.map(run_one, jobs)})
    for name in ("d7g2-note-ret-win", "d7g2-note-key-win", "d7g2-note-press-win"):
        if name in res:
            notes = [d.get("row") for d in adapt_log(res[name][0])
                     if d["kind"] == "decide" and (d.get("row") or "").startswith("I-wait/note")]
            report(res[name][1] == 0 and not notes,
                   "%s: with the Windows graphics no I-wait/note row decides (%s)" % (name, " ".join(notes) or "none"))
    p2 = diag_line(sale_out, "preskin2")
    rows = [r for r in sale_info["rows"] if r is not None]
    report(sale_rc == 0 and p2.get("mz_pair") == 18 and p2.get("nbox_id", 0) != 0 and
           p2.get("nbox_id") == p2.get("mz_id") and p2.get("nbox_x") == D7G2_SALE_X and
           p2.get("nbox_y") == D7G2_SALE_Y and p2.get("nbox_dos") == 1 and p2.get("nbox_anchor") == 0 and
           "I-city/press" in rows and rows[-1:] == ["I-menu/return-escape"] and len(sale_info["clicks"]) == 1,
           "d7g2-sale-dos: the sale question in DOS's text (pairing %s) at N (%s, %s) (DOS's (%d, %d); DOS place %s, "
           "anchor %s), decided by %s; clicks %s" % (
               p2.get("mz_pair"), p2.get("nbox_x"), p2.get("nbox_y"), D7G2_SALE_X, D7G2_SALE_Y, p2.get("nbox_dos"),
               p2.get("nbox_anchor"), " ".join(r or "-" for r in rows[-3:]), sale_info["clicks"]))
    for name, pair in (("d7g2-note-ret", "d7g2-note-ret-win"), ("d7g2-note-key", "d7g2-note-key-win"),
                       ("d7g2-note-press", "d7g2-note-press-win"), ("d7g2-gov-dos", "d7g2-gov-win"),
                       ("d7g2-sale-dos", "d7g2-sale-win")):
        if name not in res or pair not in res:
            report(False, "%s: no Windows-form pair" % name)
            continue
        out, rc = res[name]
        wout, wrc = res[pair]
        a = trace(out)
        b = trace(wout)
        diff = first_difference(a, b) if a is not None and b is not None else "no trace"
        report(diff is None and rc == wrc and a is not None and len(a["coreinput"]) > 0,
               "%s equals its Windows-form pair %s (coreinput %d, frames %d; exit %d, %d)%s" % (
                   name, pair, len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc, wrc,
                   "" if diff is None else ": first difference " + diff))
# ---- end of extension D7g2 ----


# ---- extension D7i (docs/verify/BRIEF-d7.md unit D7i; I-wait, I-menu; pdos_scn_news.h) ------------------------------
# Four edits of CAE3540B.SAV, each with civ 2 out of aliveCivsMask (turn 23 ends without an audience) and Chieftain:
# the discovery (civResearchProgress[1] 4000h: turn 24's first city pass completes the research, 1170:2460 opens
# dialog 146 with g_gameOptions bit 3 set), the newspaper (the same with bit 3 cleared: ShowNewspaper(-1) at
# 1170:269B, over the A frame), New Cabinet (byte 714h, the human's government, 0: Anarchy ends at turn 24, the
# government menu, AnnounceGovernmentChange -> ShowNewspaper(-2)) and the quiz (gameTurn 49: turn 50 % 50 == 0 with
# gameYear < 0, RunCivilizationQuiz 1088:04D3).  The keys: the Load, Space for turn 23's four units (28..31 s), then
# each scene's; the Windows form has the same keys after the Windows title's L and Return (every D7i key passes), a
# press the point the DOS run gave the core (d_press_win).
D7I_BASE = [("aliveCivsMask", 187), ("difficultyLevel", 0)]
D7I_UNITS = (28000, 29000, 30000, 31000)
D7I_OPEN = 31142850                          # the discovery's, the newspaper's and the quiz's opening (virtual us)
D7I_DISC_STEPS = 30                          # R:0ADE:198C: R:0000:04AA(30, ...)
D7I_DISC_FRAMES = 180                        # 30 steps of 6 frames (M5)
D7I_PT = (160, 100)                          # an N point inside the discovery's window
D7I_CASES = [
    # name, edits, ms, the keys after the units ((t, key) or (t, "press")), the rows after the units
    ("d7i-disc", [("civResearchProgress[1]", 0x4000)], 37000, [(36000, "press")], ["I-wait/press"]),
    ("d7i-disc-early", [("civResearchProgress[1]", 0x4000)], 34000, [(32000, "Space")], ["I-wait/key"]),
    ("d7i-news", [("civResearchProgress[1]", 0x4000), ("gameOptions", "&=0xFFF7")], 35000, [(34000, "Space")],
     ["I-pass/key"]),
    ("d7i-cab", [("byte[0x0714]", 0)], 37000, [(33000, "Return"), (36000, "Space")],
     ["I-menu/return-escape", "I-wait/key"]),
    ("d7i-quiz", [("gameTurn", 49)], 36000, [(33000, "Return"), (35000, "Space")],
     ["I-menu/return-escape", "I-wait/key"]),
]


def d7i_keys(keys, dos, info=None):
    rows = list(D_LOAD if dos else D_LOAD_W)
    for t in D7I_UNITS:
        rows += d_key(t, "Space")
    for t, k in keys:
        if k != "press":
            rows += d_key(t, k)
        elif dos:
            rows += d_press(t, D7I_PT[0], D7I_PT[1])
        else:
            rows += d_press_win(info, t)
    return rows


def d7i_runs(variant, report):
    """extension D7i: the discovery, the newspaper, New Cabinet and the quiz in the DOS profile against their Windows
    forms; the adapters' rows, the steps, the shows and presentation-diag's `news` line in the DOS-form runs"""
    WORK.mkdir(parents=True, exist_ok=True)

    def run_one(job):
        name, form, edits, ms, keys, info = job
        save = WORK / ("%s.SAV" % name.upper().replace("-", "")[:8])
        if form == "dos":
            saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, D7I_BASE + edits)
        path = WORK / ("%s-%s.hostinput" % (name, form))
        d_write(path, d7i_keys(keys, form == "dos", info), "%s in %s form (extension D7i)" % (name, form))
        opts = ["--graphics", "dos" if form == "dos" else "windows", "--presented", "1",
                "--seed-file", "%s=%s" % (save, save.name), "--file-answer", save.name]
        out, rc = execute(variant, "%s-%s" % (name, form), path, ms, opts)
        return name, out, rc

    with concurrent.futures.ThreadPoolExecutor(max_workers=5) as ex:
        dos = {n: (o, rc) for n, o, rc in ex.map(run_one, [(c[0], "dos", c[1], c[2], c[3], None) for c in D7I_CASES])}
    infos = {}
    jobs = []
    for name, edits, ms, keys, want in D7I_CASES:
        out, rc = dos[name]
        tr = trace(out)
        info = d_info(out, tr)
        infos[name] = (info, tr)
        rows = [d.get("row") for d in adapt_log(out)
                if d["kind"] == "decide" and int(d.get("virtual_us", "0")) >= D7I_UNITS[0] * 1000]
        e = info["end"]
        presses = sum(1 for _t, k in keys if k == "press")
        report(rc == 0 and rows == ["I-play/key"] * 4 + want and len(info["clicks"]) == presses and
               all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow")),
               "%s: the DOS-form actions decided by %s; clicks %s" % (name, " ".join(r or "-" for r in rows),
                                                                       info["clicks"]))
        if presses and not info["clicks"]:
            continue
        jobs.append((name, "win", edits, ms, keys, info))
    with concurrent.futures.ThreadPoolExecutor(max_workers=5) as ex:
        win = {n: (o, rc) for n, o, rc in ex.map(run_one, jobs)}
    for name, edits, ms, keys, want in D7I_CASES:
        if name not in win:
            report(False, "%s: no Windows-form pair (no click to pair)" % name)
            continue
        out, rc = dos[name]
        wout, wrc = win[name]
        a = infos[name][1]
        b = trace(wout)
        diff = first_difference(a, b) if a is not None and b is not None else "no trace"
        report(diff is None and rc == wrc,
               "%s equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
                   name, len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc, wrc,
                   "" if diff is None else ": first difference " + diff))
        dg = diag_line(out, "news")
        wdg = diag_line(wout, "news")
        keys = ("news", "news_a", "cabinets", "discs", "disc_fades", "quizzes", "quiz_texts", "cells", "dos_texts",
                "ends")
        report(len(dg) > 0 and all(wdg.get(k) == dg.get(k) for k in keys),
               "%s-win: with the Windows graphics the same DOS scenes kept behind them for a switch (presentation-diag "
               "`news` %s)" % (name, " ".join("%s %d" % (k, wdg.get(k, -9)) for k in keys)))

    def steps(name, op):
        return [x for x in d7a_steps(dos[name][0]) if x[1] == op]

    def n_shows(name, t0, t1):
        return [x for x in d7a_shows(dos[name][0]) if t0 < x[0] < t1]

    def diag(name, want):
        dg = diag_line(dos[name][0], "news")
        report(all(dg.get(k) == v for k, v in want.items()) and dg.get("pic_missing") == 0 and
               dg.get("unread") == 0 and dg.get("ends") == 1,
               "%s: presentation-diag `news` %s" % (name, " ".join("%s %d" % kv for kv in sorted(dg.items()))))

    # the discovery: row 23 (dialog 146), the fade (TX) from the opening, the end at the press; ended early by Space
    news, fade, faded, end = (steps("d7i-disc", k) for k in ("news", "fade", "disc_faded", "news_end"))
    t0 = news[0][2] if news else 0
    report([(x[3], x[4]) for x in news] == [("R:0ADE:1584", 23)] and
           t0 == D7I_OPEN and len(fade) == 1 and fade[0][2] == t0 and fade[0][4] == D7I_DISC_STEPS and
           len(faded) == 1 and faded[0][2] == t0 + d7j_frame_us(D7I_DISC_FRAMES) and
           len(end) == 1 and end[0][2] >= 36000 * 1000 and end[0][4] == 0,
           "d7i-disc: timeline.log news %s, fade %s, disc_faded %s (frame %d), news_end %s" % (
               [(x[4], x[2]) for x in news], [(x[4], x[2]) for x in fade[:1]], [x[2] for x in faded],
               D7I_DISC_FRAMES, [(x[4], x[2]) for x in end]))
    sh = n_shows("d7i-disc", t0, end[0][2] if end else 0)
    report(len(sh) > 0 and all((w, h) == (320, 200) for _u, w, h in sh),
           "d7i-disc: the DOS profile shows the 320x200 N frame while the discovery shows (%d shows)" % len(sh))
    diag("d7i-disc", {"discs": 1, "disc_fades": 1, "cells": 1, "dos_texts": 1, "core_texts": 0, "news": 0})
    faded, end = steps("d7i-disc-early", "disc_faded"), steps("d7i-disc-early", "news_end")
    report(not faded and len(end) == 1 and 32000 * 1000 <= end[0][2] < D7I_OPEN + d7j_frame_us(D7I_DISC_FRAMES),
           "d7i-disc-early: Space during the fade ends the discovery (news_end %s, disc_faded %s)" % (
               [x[2] for x in end], [x[2] for x in faded]))
    diag("d7i-disc-early", {"discs": 1, "disc_fades": 0})
    # the newspaper over the A frame
    news, shown, end = (steps("d7i-news", k) for k in ("news", "news_shown", "news_end"))
    report([(x[3], x[4], x[2]) for x in news] == [("O21:0000", 101, D7I_OPEN)] and len(shown) == 1 and
           shown[0][4] == 1 and len(end) == 1 and end[0][2] >= 34000 * 1000,
           "d7i-news: timeline.log news %s, news_shown %s, news_end %s" % (
               [(x[3], x[4]) for x in news], [x[4] for x in shown], [x[2] for x in end]))
    sh = n_shows("d7i-news", D7I_OPEN, end[0][2] if end else 0)
    report(len(sh) > 0 and all((w, h) != (320, 200) for _u, w, h in sh),
           "d7i-news: the DOS profile shows the A frame with the newspaper (%d shows)" % len(sh))
    diag("d7i-news", {"news": 1, "news_a": 1, "dos_texts": 2})      # DOS's sentence as the headline, DOS's slogan
    # New Cabinet: an N frame from AnnounceGovernmentChange's newspaper
    news, end = steps("d7i-cab", "news"), steps("d7i-cab", "news_end")
    report([(x[3], x[4]) for x in news] == [("O5:1BA2", 119)] and news[0][2] >= 33000 * 1000 and len(end) == 1 and
           end[0][2] >= 36000 * 1000,
           "d7i-cab: timeline.log news %s, news_end %s" % ([(x[3], x[4], x[2]) for x in news],
                                                          [x[2] for x in end]))
    sh = n_shows("d7i-cab", news[0][2] if news else 0, end[0][2] if end else 0)
    report(len(sh) > 0 and all((w, h) == (320, 200) for _u, w, h in sh),
           "d7i-cab: the DOS profile shows the 320x200 N frame while New Cabinet shows (%d shows)" % len(sh))
    diag("d7i-cab", {"cabinets": 1, "news": 0})
    # the quiz: its answers the re-skinned box (I-menu), its result's wait I-wait, the exit kind 1B44
    news, end = steps("d7i-quiz", "news"), steps("d7i-quiz", "news_end")
    rets = [x for x in steps("d7i-quiz", "return") if end and x[2] >= end[0][2]]
    report([(x[3], x[4], x[2]) for x in news] == [("O16:002C", 26, D7I_OPEN)] and len(end) == 1 and
           end[0][4] == 1 and end[0][2] >= 35000 * 1000 and len(rets) >= 1 and rets[0][3] == "R:0238:1B44",
           "d7i-quiz: timeline.log news %s, news_end %s, return %s" % (
               [(x[3], x[4]) for x in news], [(x[4], x[2]) for x in end], [x[3] for x in rets[:1]]))
    sh = n_shows("d7i-quiz", D7I_OPEN, end[0][2] if end else 0)
    report(len(sh) > 0 and all((w, h) == (320, 200) for _u, w, h in sh),
           "d7i-quiz: the DOS profile shows the 320x200 N frame while the quiz shows (%d shows)" % len(sh))
    diag("d7i-quiz", {"quizzes": 1, "quiz_texts": 2, "cells": 1})
# ---- end of extension D7i ----

# ---- extension D7h2 (the user's D7h-6 report: the production menu stayed over the DOS entry page) -------------------
# DOS's entry page (O8:062A) is the whole screen while it shows; the box it was called from comes back after it.  The
# page is now set above every box of both canvases (pdos_scn_pedia.h PDOS_PEDIA_COVER_N_ID / _A_ID).
#   d7h2-help: S3 to the city screen (Return at 52 s), c (the production list), Alt+H on its bar's row (the DOS list's
#   help: the row's click and the Help button's), Space (page B), Return (the end) <-> the Windows form: the same lines,
#   c as its character, the two clicks where the DOS run gave them, Space and Return.  Frames: every DOS show of the
#   page has none of the menu's pixels (the pixels where the menu's frame differs from the city screen's before it),
#   the show after the end equals the menu's show before Alt+H (the menu back unchanged).
#   d7h2-research: D7g's CHIEF.SAV, the units, the discovery and the advance's page (D7G_ROWS' keys), Alt+H on the
#   research choice (an A box), Space (page B), Space (the end): no A frame while either entry page shows (the page
#   alone), the covers counted for both entries.
D7H2_KEY = 52700                            # c: the production list
D7H2_HELP = 53500                           # Alt+H on the list's bar row
D7H2_PAGE_B = 55000                         # Space: page B
D7H2_END = 56000                            # Return: the entry's end
D7H2_MS = 57000
D7H2_RHELP = 36000                          # d7h2-research: Alt+H on the research choice
D7H2_RKEYS = (37500, 38500)                 # Space on its page A and page B
D7H2_RMS = 40000
D7H2_ALT_H = ("hkey down 48 23 alt ch 68", "hkey up 48 23")


def d7h2_alt_h(t):
    return [("at", t, D7H_KEYS["Alt"][0]), ("at", t + 50, D7H2_ALT_H[0]), ("at", t + 100, D7H2_ALT_H[1]),
            ("at", t + 150, D7H_KEYS["Alt"][1])]


def d7h2_bmp(path):
    """a 24-bit dump's pixels as rows of bytes (top-down), with its size"""
    import struct
    b = path.read_bytes()
    off = struct.unpack_from("<I", b, 10)[0]
    w, h = struct.unpack_from("<ii", b, 18)
    stride = ((w * 24 + 31) // 32) * 4
    rows = [b[off + stride * (abs(h) - 1 - y if h > 0 else y):][:3 * w] for y in range(abs(h))]
    return w, abs(h), rows


def d7h2_shows(out, dump):
    """presented.log's tick and view shows [(us, w, h, dump file)]; the dump files follow them with the offset at
    which every size matches (the first show has none)"""
    import struct
    path = out / "presented.log"
    got = []
    for l in path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []:
        w = l.split()
        if len(w) >= 11 and w[0] == "presented" and w[3] == "virtual_us" and "w" in w and "h" in w:
            got.append((int(w[4]), int(w[w.index("w") + 1]), int(w[w.index("h") + 1])))
    files = sorted(dump.glob("tick-*.bmp"))
    sizes = []
    for f in files:
        b = f.read_bytes()[:26]
        x, y = struct.unpack_from("<ii", b, 18)
        sizes.append((x, abs(y)))
    best = (0, -1)
    for off in range(0, 4):
        ok = sum(1 for j, s in enumerate(sizes) if j + off < len(got) and got[j + off][1:] == s)
        if ok > best[1]:
            best = (off, ok)
    off = best[0]
    return [(us, w, h, files[i - off] if 0 <= i - off < len(files) else None) for i, (us, w, h) in enumerate(got)]


def d7h2_runs(variant, report):
    """extension D7h2: the DOS entry page above the production list (an N box) and the research choice (an A box)"""
    WORK.mkdir(parents=True, exist_ok=True)
    script, _ms, s3x = s3_row()
    lines = [("at", t, f) for t, f in host_form(script) if t < D7H2_KEY]
    dump = BUILD / "harness" / variant / "adapt" / "d7h2-help-dos-dump"
    if dump.exists():
        shutil.rmtree(dump)
    dos_rows = lines + d_chord(D6D_SWITCH_MS) + [("at", D7H2_KEY, D7F_CHAR["c"][0]),
                                                 ("at", D7H2_KEY + 50, D7F_CHAR["c"][1])] + \
        d7h2_alt_h(D7H2_HELP) + d_key(D7H2_PAGE_B, "Space") + d_key(D7H2_END, "Return")
    path = WORK / "d7h2-help-dos.hostinput"
    d_write(path, dos_rows, "d7h2-help in DOS form (extension D7h2)")
    dos_out, rc_dos = execute(variant, "d7h2-help-dos", path, D7H2_MS,
                              list(s3x) + ["--presented", "2", "--dump-presented", str(dump)])
    a = trace(dos_out)
    info = d_info(dos_out, a)
    rows = [d.get("row") for d in adapt_log(dos_out)
            if d["kind"] == "decide" and int(d.get("virtual_us", "0")) >= D7H2_KEY * 1000]
    want = ["I-city/key", "I-menu/list-mod", "I-menu/list-key", "I-pedia/page-key", "I-pedia/page-key"]
    downs = [(int(w[2]), int(w[10]), int(w[12])) for w in (l.split() for l in (a or {}).get("coreinput", []))
             if len(w) >= 13 and w[4] == "0201" and int(w[2]) >= D7H2_HELP * 1000]
    report(rows == want and len(downs) == 2 and rc_dos == 0,
           "d7h2-help: decided by %s; Alt+H gave the core the list row's click and the Help button's %s (exit %d)" % (
               " ".join(r or "-" for r in rows) or "(none)", [(x, y) for _t, x, y in downs], rc_dos))
    st = d7a_steps(dos_out)
    pages = [s for s in st if s[1] == "pedia_page" and s[2] >= D7H2_HELP * 1000]
    end = [s for s in st if s[1] == "pedia_end" and s[2] >= D7H2_HELP * 1000]
    report(len(pages) == 2 and pages[0][3] == "O8:062A" and pages[0][4] == 200 and pages[1][3] == "O8:087D" and
           len(end) == 1 and end[0][2] >= D7H2_END * 1000,
           "d7h2-help: timeline.log's pages %s and end %s" % ([(s[2], s[3], s[4]) for s in pages],
                                                             [(s[2], s[3], s[4]) for s in end]))
    shows = d7h2_shows(dos_out, dump)
    t_open = pages[0][2] if pages else None
    t_end = end[0][2] if end else None
    n_city = [s for s in shows if s[1:3] == (320, 200) and s[0] < D7H2_KEY * 1000]
    n_menu = [s for s in shows if s[1:3] == (320, 200) and s[0] < D7H2_HELP * 1000]
    on_page = [s for s in shows if t_open is not None and t_end is not None and t_open <= s[0] < t_end and
               s[1:3] == (320, 200)]
    after = [s for s in shows if t_end is not None and s[0] >= t_end and s[1:3] == (320, 200)]
    ok = bool(n_city and n_menu and on_page and after and all(s[3] is not None for s in [n_city[-1], n_menu[-1]] +
                                                               on_page + after[:1]))
    shown = []
    mask_n = 0
    back_same = False
    if ok:
        _w, _h, city = d7h2_bmp(n_city[-1][3])
        _w, _h, menu = d7h2_bmp(n_menu[-1][3])
        mask = [(y, x) for y in range(200) for x in range(320) if city[y][3 * x:3 * x + 3] != menu[y][3 * x:3 * x + 3]]
        mask_n = len(mask)
        for s in on_page:
            _w, _h, pg = d7h2_bmp(s[3])
            same = sum(1 for y, x in mask if pg[y][3 * x:3 * x + 3] == menu[y][3 * x:3 * x + 3])
            shown.append(same)
        back_same = d7h2_bmp(after[0][3])[2] == menu
    report(ok and mask_n > 1000 and all(n * 20 < mask_n for n in shown) and back_same,
           "d7h2-help: the menu's %d pixels (its frame against the city screen's): of them in the page's %d shows %s "
           "(each under 5%%: no menu drawn over the page); the show after the end equals the menu's before Alt+H: %s" % (
               mask_n, len(on_page), shown, back_same))
    # extension D7h3 (D7h2's finding 1): from Alt+H to the entry's end only N shows (no A frame at the entry's
    # opening: the city dialog of the Windows form never presented between the list and the page)
    a_shows = [(s[0], s[1], s[2]) for s in shows
               if t_end is not None and D7H2_HELP * 1000 <= s[0] <= t_end and s[1:3] != (320, 200)]
    n_shows = [s for s in shows if t_end is not None and D7H2_HELP * 1000 <= s[0] <= t_end]
    dp = diag_line(dos_out, "pedia")
    report(t_end is not None and n_shows and not a_shows and dp.get("holds") == 1,
           "d7h3-help: %d shows from Alt+H to the entry's end, A shows among them %s (none: the N frame held from the "
           "entry's opening); presentation-diag `pedia` holds %s" % (len(n_shows), a_shows, dp.get("holds")))
    report(dp.get("covers") == 1 and dp.get("nopic") == 1 and dp.get("restores") == 1 and dp.get("unread") == 0,
           "d7h2-help: presentation-diag `pedia` covers %s nopic %s restores %s unread %s" % (
               dp.get("covers"), dp.get("nopic"), dp.get("restores"), dp.get("unread")))
    # the Windows form: the same lines, c as its character, the DOS run's two clicks at its syncs
    win = lines + [("at", D7H2_KEY, D7F_CHAR["c"][2])]
    for k, (tu, x, y) in enumerate(downs):
        win += win_click(tu // 1000 - 1, x, y)
    win += d_key(D7H2_PAGE_B, "Space") + d_key(D7H2_END, "Return")
    wpath = WORK / "d7h2-help-win.hostinput"
    d_write(wpath, win, "d7h2-help in Windows form (extension D7h2)")
    win_out, rc_win = execute(variant, "d7h2-help-win", wpath, D7H2_MS, list(s3x) + ["--presented", "1"])
    b = trace(win_out)
    diff = first_difference(a, b) if a is not None and b is not None else "no trace"
    report(diff is None and rc_dos == rc_win and a is not None and len(a["coreinput"]) > 0,
           "d7h2-help equals its Windows-form pair (coreinput %d, frames %d; exit %d, %d)%s" % (
               len(a["coreinput"]) if a else 0, len(a["frames"]) if a else 0, rc_dos, rc_win,
               "" if diff is None else ": first difference " + diff))
    # the research choice (an A box): the entry pages alone, no A frame while they show
    save = WORK / D7G_SAVE
    saveedit.edit(DOSDATA.parent / "gamedata" / "CAE3540B.SAV", save, D7G_EDIT)
    rrows = list(D_LOAD)                  # extension D7g2: a copy (+= below extended D_LOAD itself for later runs)
    for t in D7G_UNITS + D7G_DISC + (D7G_PAGE,):
        rrows += d_key(t, "Space")
    rrows += d7h2_alt_h(D7H2_RHELP) + d_key(D7H2_RKEYS[0], "Space") + d_key(D7H2_RKEYS[1], "Space")
    rpath = WORK / "d7h2-research-dos.hostinput"
    d_write(rpath, rrows, "d7h2-research in DOS form (extension D7h2)")
    r_out, rc_r = execute(variant, "d7h2-research-dos", rpath, D7H2_RMS,
                          ["--graphics", "dos", "--presented", "1", "--seed-file", "%s=%s" % (save, D7G_SAVE),
                           "--file-answer", D7G_SAVE])
    rst = d7a_steps(r_out)
    rp = [s for s in rst if s[1] == "pedia_page" and s[3] == "O8:062A"]
    re_ = [s for s in rst if s[1] == "pedia_end"]
    spans = list(zip([s[2] for s in rp], [s[2] for s in re_]))
    rshows = d7a_shows(r_out)
    # a show at a page's opening instant precedes its drawing (the core's present before ShowPediaEntry, the same
    # virtual microsecond): counted apart, not a show of the page
    inside = [s for s in rshows if any(a0 < s[0] < a1 or (s[0] == a0 and (s[1], s[2]) == (320, 200))
                                       for a0, a1 in spans)]
    opening = [s for s in rshows if any(s[0] == a0 and (s[1], s[2]) != (320, 200) for a0, _a1 in spans)]
    help_rows = [d.get("row") for d in adapt_log(r_out)
                 if d["kind"] == "decide" and int(d.get("virtual_us", "0")) >= D7H2_RHELP * 1000]
    dr = diag_line(r_out, "pedia")
    report(len(spans) == 2 and spans[1][0] >= D7H2_RHELP * 1000 and inside and
           all((w, h) == (320, 200) for _u, w, h in inside) and dr.get("covers") == 2 and rc_r == 0,
           "d7h2-research: the advance's page and the research choice's help %s, %d shows in them all 320x200 (no A "
           "frame: the research choice's box not over the page; %d A show(s) at an opening instant, before its "
           "drawing); covers %s; the help's rows %s (exit %d)" % (
               spans, len(inside), len(opening), dr.get("covers"), " ".join(r or "-" for r in help_rows), rc_r))
# ---- end of extension D7h2 ----


# ---- extension D4c2 (ext-d1-draft-C.md C.15.4): DOS-form scripts against Windows-form pairs --------------
D_CHECKPOINTS = ["--checkpoint", "title-choice=11E0:0735", "--checkpoint", "after-worldgen=11E0:01B2",
                 "--checkpoint", "birth-end=11E0:01F7"]
# host-form keys (press, release): the user's, and the letters the translations produce (each the core item's
# first character, C.12.3: S, P, Q)
D_KEYS = {"X": ("hkey down 58 2D ch 78", "hkey up 58 2D"), "N": ("hkey down 4E 31 ch 6E", "hkey up 4E 31"),
          "e": ("hkey down 45 12 ch 65", "hkey up 45 12"), "q": ("hkey down 51 10 ch 71", "hkey up 51 10"),
          "Down": ("hkey down 28 150", "hkey up 28 150"), "Up": ("hkey down 26 148", "hkey up 26 148"),
          "Return": ("hkey down 0D 1C ch 0D", "hkey up 0D 1C"), "Space": ("hkey down 20 39 ch 20", "hkey up 20 39"),
          "S": ("hkey down 53 1F ch 53", "hkey up 53 1F"), "P": ("hkey down 50 19 ch 50", "hkey up 50 19"),
          "Q": ("hkey down 51 10 ch 51", "hkey up 51 10"),
          "C": ("hkey down 43 2E ch 43", "hkey up 43 2E"), "Escape": ("hkey down 1B 01 ch 1B", "hkey up 1B 01"),
          # extension D5d: the name pages' keys (Ins and the Left it produces have no character)
          "A": ("hkey down 41 1E ch 41", "hkey up 41 1E"), "b": ("hkey down 42 30 ch 62", "hkey up 42 30"),
          "Insert": ("hkey down 2D 152", "hkey up 2D 152"), "Left": ("hkey down 25 14B", "hkey up 25 14B"),
          # extension D5e: the title box's hotkey c (Customize World)
          "c": ("hkey down 43 2E ch 63", "hkey up 43 2E"),
          # extension D5f: the title box's hotkeys v (View Hall of Fame) and l (Load), the core items' letters
          "v": ("hkey down 56 2F ch 76", "hkey up 56 2F"), "V": ("hkey down 56 2F ch 56", "hkey up 56 2F"),
          "l": ("hkey down 4C 26 ch 6C", "hkey up 4C 26"), "L": ("hkey down 4C 26 ch 4C", "hkey up 4C 26")}
HOST_W, HOST_H = 640, 480                  # the harness's default view
PEND_LIMIT_US = 10000000                   # pdos_pend.h PDOS_PEND_LIMIT_US (P22): a release comes within it
# the DOS title box (C.7, B 4.4): drawn at (100, 140); its row k's middle at y 140 + 4 + 8 k + 4 (item 0 on the
# box's first line, 8-pixel lines; R:1D05:018A..019E's row query); the case checks the row the filter decided
BOX_ROW3 = (110, 140 + 4 + 8 * 3 + 4)


def d_key(t, k, dt=50):
    """a user's key: its press at t, its release dt later"""
    return [("at", t, D_KEYS[k][0]), ("at", t + dt, D_KEYS[k][1])]


def d_pair(kind, when, k):
    """a produced key: press and release at one sync (`at` the user's action's time, or `sync` N)"""
    return [(kind, when, D_KEYS[k][0]), (kind, when, D_KEYS[k][1])]


def n_host(x, y):
    """the host pixel whose N point is (x, y): present_layout_compute's integer policy with square pixels (the
    harness's defaults) puts the 320x200 N frame at k = min(640 // 320, 480 // 200) = 2, centred; the middle
    of the k x k square maps back to (x, y) (present_map_point)"""
    k = max(1, min(HOST_W // 320, HOST_H // 200))
    ox, oy = (HOST_W - 320 * k) // 2, (HOST_H - 200 * k) // 2
    return ox + k * x + k // 2, oy + k * y + k // 2


def d_click(i):
    """the Windows form of the DOS run's produced click: a move, a press and a release at the user's release
    time, at the host pixel of its virtual-screen point (640x480: the point itself)"""
    x, y = i["click"]
    return [("at", 26100, "hmouse move %d %d" % (x, y)), ("at", 26100, "hmouse ldown %d %d" % (x, y)),
            ("at", 26100, "hmouse lup %d %d" % (x, y))]


def d_click_at(i, t):
    """d_click at the user's release time t (extension D5c)"""
    x, y = i["click"]
    return [("at", t, "hmouse move %d %d" % (x, y)), ("at", t, "hmouse ldown %d %d" % (x, y)),
            ("at", t, "hmouse lup %d %d" % (x, y))]


def d_press(t, x, y, dt=100):
    """a user's left press and release at the N point (x, y) (extension D5c)"""
    return [("at", t, "hmouse ldown %d %d" % n_host(x, y)), ("at", t + dt, "hmouse lup %d %d" % n_host(x, y))]


D_TITLE_X = d_key(22000, "X")              # ends the DOS intro early; consumed (the core at its ready title)
# extension D5c (C.15.4 case 9): the title's Return, the core's Birth skip, then the setup pages from D_SETUP_T;
# the DOS box at (160, 35) in font 7 (8-pixel rows, one header line: row k's middle at y 35 + 4 + 8 (k + 1) + 4,
# R:1D05:018A..019E); row 5 of the competition page is where D5c's Go Back row was (D5cR: below the box's rows)
D_SETUP = D_TITLE_X + d_key(24500, "Return") + d_key(34000, "X")
D_SETUP_W = d_key(24500, "Return") + d_key(34000, "X")
D_SETUP_T = 38000
D_SETUP_ROWS = ["I-intro/key/core-title", "I-title/return/core-title", "I-birth/key"]
SETUP_ROW5 = (180, 35 + 4 + 8 * 6 + 4)
# extension D5d (C.15.4 case 9): the name pages from D_TEXT_T (the tribe name after Custom., then the leader
# name), dialog 151 from D_WAIT_T (the core's RunNewGameSetup at its WaitForKeyOrClick)
D_TEXT_T = D_SETUP_T + 6000
D_WAIT_T = D_SETUP_T + 12000
D_TEXT_KEYS = d_key(D_TEXT_T, "A") + d_key(D_TEXT_T + 300, "b") + d_key(D_TEXT_T + 600, "Insert") + \
    d_key(D_TEXT_T + 900, "Return") + d_key(D_TEXT_T + 3000, "Return")
D_TEXT_KEYS_W = d_key(D_TEXT_T, "A") + d_key(D_TEXT_T + 300, "b") + d_pair("at", D_TEXT_T + 600, "Space") + \
    d_pair("at", D_TEXT_T + 600, "Left") + d_key(D_TEXT_T + 900, "Return") + d_key(D_TEXT_T + 3000, "Return")
# D5cR: the tribe page's Return while the core preselects Custom. chooses the bar's row 0 (the first tribe: a click on
# item 1, then Return at the release), so the leader name page follows at once
D_ACCEPT = d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") + d_key(D_SETUP_T + 4000, "Return") + \
    d_key(D_TEXT_T, "Return")
D_ACCEPT_ROWS = ["I-setup/return/core-ready", "I-setup/return/core-ready", "I-setup/bar-choose/core-ready",
                 "I-text/edit/core-ready"]
WAIT_POINT = (160, 100)                     # a press anywhere on dialog 151's screen (N point)
# extension D5e (C.15.4 case 10): Customize World from the title (its hotkey c, Return), the questions from
# D_CUSTOM_T (the transition's 31 frames end well before); question q's frameless box at (200, 1 + 50 q), a header
# line, then 8-pixel rows: item k's middle at y 1 + 50 q + 4 + 8 (k + 1) + 4 (R:1D05:018A..019E); k = 3 is where
# ruling 5's Cancel row was on the current question (D5eR: below the box's three rows)
D_CUSTOM = D_TITLE_X + d_key(24500, "c") + d_key(25000, "Return")
D_CUSTOM_W = d_pair("at", 24500, "C") + d_key(25000, "Return")
D_CUSTOM_T = 27000
D_CUSTOM_ROWS = ["I-intro/key/core-title", "I-title/hotkey/core-title", "I-title/return/core-title"]
# extension D5f (decision 7): View Hall of Fame from the title (its hotkey v, Return), the DOS Hall of Fame from
# D_FAME_T (drawn at ShowHallOfFame's entry); Load a Saved Game (its hotkey l, Return), cancelled by the harness
D_FAME = D_TITLE_X + d_key(24500, "v") + d_key(25000, "Return")
D_FAME_W = d_pair("at", 24500, "V") + d_key(25000, "Return")
D_FAME_T = 28000
D_LOAD = D_TITLE_X + d_key(24500, "l") + d_key(25000, "Return")
D_LOAD_W = d_pair("at", 24500, "L") + d_key(25000, "Return")


def custom_row(q, k):
    """the N point of question q's row k (extension D5e)"""
    return 230, 1 + 50 * q + 4 + 8 * (k + 1) + 4


def d_accept_w(i):
    """D_ACCEPT's Windows form (D5cR): the click on the tribe page's item 1 and Return at its release"""
    return d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") + d_clicks(i, 0, D_SETUP_T + 4000) + \
        d_pair("sync", i["rel"][0], "Return") + d_key(D_TEXT_T, "Return")


def d_chord(t):
    """the profile chord (Ctrl+Shift+Backspace) from t, its lines 10 ms apart (extension D5eR)"""
    return [("at", t + 10 * j, f) for j, f in enumerate(PROFILE)]


def win_click(t, x, y):
    """a host click at (x, y) while the Windows profile is shown (640x480: the virtual screen's point)"""
    return [("at", t, "hmouse move %d %d" % (x, y)), ("at", t, "hmouse ldown %d %d" % (x, y)),
            ("at", t, "hmouse lup %d %d" % (x, y))]


def region(q, i):
    """dialog 143's Region 0x323 + 4q + i at 640x480 (the points d-custom-choices' DOS run gave the core)"""
    return 110 + 88 * i, 120 + 78 * q


TRIBE_CUSTOM = (368, 140)                   # the tribe list's Custom. (item 0) control at 640x480
GOBACK = (469, 319)                         # extension D5K: the setup MenuZ dialog's Go Back (button 102) at 640x480
CUSTOM_CANCEL = (540, 386)                  # extension D5K: dialog 143's Cancel (0x66) at 640x480
# d-custom-sync's Windows radio clicks (t, group, item): each changes the core's selection (group 1: Down selected
# item 2 before the switch), group 3 is a question the DOS view has not reached yet
D_SYNC_WIN = [(D_CUSTOM_T + 2500, 0, 0), (D_CUSTOM_T + 3000, 1, 1), (D_CUSTOM_T + 3500, 3, 2)]


def diag_line(out, key):
    """presentation-diag.log's line `key ...` as {name: int}"""
    path = out / "presentation-diag.log"
    for l in path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []:
        w = l.split()
        if w and w[0] == key:
            return {w[k]: int(w[k + 1]) for k in range(1, len(w) - 1, 2)}
    return {}


def timeline(out):
    path = out / "timeline.log"
    return path.read_text(encoding="utf-8", errors="replace").splitlines() if path.is_file() else []


def step_us(l):
    w = l.split()
    return int(w[w.index("us") + 1]) if "us" in w else -1


def step_arg(l):
    w = l.split()
    return int(w[w.index("arg") + 1]) if "arg" in w else -1


def check_sync(dos_out, win_out, info):
    """D5eR item 2 (a)..(c): no stale DOS box at any show in either run, both profiles shown in the DOS-form run, and
    each Windows radio click on a drawn box's group (0, 1) shown in the DOS view within 20 ms"""
    a = diag_line(dos_out, "custom_sync")
    b = diag_line(win_out, "custom_sync")
    sel = [(step_us(l), step_arg(l)) for l in timeline(dos_out) if " custom_sel " in l]
    seen = []
    for t, q, i in D_SYNC_WIN:
        if q <= 1:
            seen.append(any(t * 1000 <= us <= t * 1000 + 20000 and arg == 4 * q + i for us, arg in sel))
    return [(bool(a) and bool(b) and a.get("stale_dos", -1) == 0 and a.get("stale_windows", -1) == 0 and
             b.get("stale_dos", -1) == 0 and b.get("stale_windows", -1) == 0 and a.get("shows_dos", 0) > 0 and
             a.get("shows_windows", 0) > 0,
             "d-custom-sync: custom_sync DOS-form %s; Windows-form %s (no stale DOS box at any show; both profiles "
             "shown)" % (" ".join("%s %d" % kv for kv in a.items()) or "missing",
                         " ".join("%s %d" % kv for kv in b.items()) or "missing")),
            (all(seen) and len(seen) == 2,
             "d-custom-sync: the Windows clicks on groups 0 and 1 shown in the drawn DOS boxes within 20 ms "
             "(custom_sel %s)" % ", ".join("%d@%.3f" % (arg, us / 1e6) for us, arg in sel))]


def check_switch_custom(dos_out, win_out, info):
    """D5cR: the Windows profile's Custom. choice, then the switch: the DOS name box (setup_name step 3 after
    Custom.) drawn before the switch and the DOS profile shown after it"""
    tl = timeline(dos_out)
    names = [step_us(l) for l in tl if " setup_name " in l and step_arg(l) == 3 * 256 + 1]
    sw = []
    pr = dos_out / "profiles.log"
    for l in pr.read_text(encoding="utf-8", errors="replace").splitlines() if pr.is_file() else []:
        w = l.split()
        if len(w) >= 7 and w[0] == "switch" and w[4] == "windows" and w[6] == "dos":   # switch virtual_us N from a to b
            sw.append(int(w[2]))
    shown = []
    ps = dos_out / "presented.log"
    for l in ps.read_text(encoding="utf-8", errors="replace").splitlines() if ps.is_file() else []:
        w = l.split()
        if len(w) > 6 and w[0] == "presented" and w[2] in ("tick", "view") and "profile" in w and \
                w[w.index("profile") + 1] == "dos":
            shown.append(int(w[w.index("virtual_us") + 1]))
    ok = bool(names) and len(sw) == 1 and names[0] < sw[0] and any(t >= sw[0] for t in shown)
    return [(ok, "d-switch-custom: the DOS name box (setup_name 769) at %s, the switch to DOS at %s, DOS shows after "
                 "it %d" % (", ".join("%.3f" % (t / 1e6) for t in names) or "none",
                            ", ".join("%.3f" % (t / 1e6) for t in sw) or "none",
                            sum(1 for t in shown if sw and t >= sw[0])))]


def steps_check(name, want, switches):
    """extension D5K: a check of the DOS-form run's timeline: each (step, arg, from ms, to ms) shown in its window,
    and the profile switches"""
    def check(dos_out, win_out, info):
        tl = timeline(dos_out)
        miss = [w for w in want if not any(" %s " % w[0] in l and step_arg(l) == w[1] and
                                           w[2] * 1000 <= step_us(l) < w[3] * 1000 for l in tl)]
        sw = end_counts(dos_out).get("switches", -1)
        return [(not miss and sw == switches,
                 "%s: the DOS-form run shows %s; switches %d%s" % (
                     name, ", ".join("%s %d in %.1f..%.1f s" % (w[0], w[1], w[2] / 1e3, w[3] / 1e3) for w in want), sw,
                     "" if not miss else "; missing " + ", ".join("%s %d" % (w[0], w[1]) for w in miss)))]
    return check


def checks(*fns):
    """extension D5P: several checks of one case"""
    def check(dos_out, win_out, info):
        return [r for f in fns for r in f(dos_out, win_out, info)]
    return check


def dos_frames(out):
    """presented.log's shows of the DOS profile's 320x200 N frame: [(virtual us, sha256)] (extension D5P)"""
    ps = out / "presented.log"
    res = []
    for l in ps.read_text(encoding="utf-8", errors="replace").splitlines() if ps.is_file() else []:
        w = l.split()
        if len(w) >= 13 and w[0] == "presented" and "profile" in w and w[w.index("profile") + 1] == "dos" and \
                "w" in w and w[w.index("w") + 1] == "320" and "sha256" in w:
            res.append((int(w[w.index("virtual_us") + 1]), w[w.index("sha256") + 1]))
    return res


def title_return(name, t0, t1, how, shape, t_title, a0, a1, ref=None):
    """extension D5P: the DOS view's return to the title menu in t0..t1 ms: `title_picture` with arg `how` (1 the
    hand-over's snapshot, 0 composed; None: no title_picture, a DOS-side return) and `title_shape` `shape` (1
    square, 0 the 4:3 sub-screen kept).  The title frame: the last DOS frame shown before t_title ms (the title
    box on the title picture at row 0) in this run, or in the run `ref` (a sibling output; this run showed no DOS
    frame before).  presented.log has a line per changed frame: for a Windows-side return every DOS frame shown in
    a0..a1 ms (from the chord back to the next DOS key) is the title frame; for a DOS-side return the last one
    there is not (the box over the sub-screen)"""
    def check(dos_out, win_out, info):
        tl = timeline(dos_out)
        pic = [step_arg(l) for l in tl if " title_picture " in l and t0 * 1000 <= step_us(l) < t1 * 1000]
        shp = [step_arg(l) for l in tl if " title_shape " in l and t0 * 1000 <= step_us(l) < t1 * 1000]
        fr = dos_frames(dos_out)
        before = [s for us, s in dos_frames(dos_out.parent / ref if ref else dos_out) if us < t_title * 1000]
        after = [s for us, s in fr if a0 * 1000 <= us < a1 * 1000]
        if how is None:
            ok_pic = not pic
            ok_fr = len(after) >= 1 and bool(before) and after[-1] != before[-1]
        else:
            ok_pic = pic == [how]
            ok_fr = len(after) >= 1 and bool(before) and set(after) == {before[-1]}
        return [(ok_pic and shp == [shape] and ok_fr,
                 "%s: %s return in %.1f..%.1f s: title_picture %s, title_shape %s; the DOS frames shown in "
                 "%.1f..%.1f s: %s; the title frame (%s, before %.1f s) %s" % (
                     name, "a DOS-side" if how is None else "a Windows-side", t0 / 1e3, t1 / 1e3, pic or "none",
                     shp or "none", a0 / 1e3, a1 / 1e3, " ".join(s[:12] for s in after) or "none", ref or "this run",
                     t_title / 1e3, before[-1][:12] if before else "none"))]
    return check


def d_clicks(i, n, t):
    """d_click_at for the DOS run's produced click n (extension D5e: several clicks)"""
    x, y = i["clicks"][n]
    return [("at", t, "hmouse move %d %d" % (x, y)), ("at", t, "hmouse ldown %d %d" % (x, y)),
            ("at", t, "hmouse lup %d %d" % (x, y))]


def d_rpress(t, x, y, dt=100):
    """a user's right press and release at the N point (x, y) (extension D5e)"""
    return [("at", t, "hmouse rdown %d %d" % n_host(x, y)), ("at", t + dt, "hmouse rup %d %d" % n_host(x, y))]


def d_press_win(i, t, dt=100, n=0):
    """the Windows form of a passed class-X press: a move and the press at t at the point the DOS run gave the
    core, the release dt later where the DOS run's release went (its own point when it meets the A frame,
    C.12.2: the press ends dialog 151's wait and view) (extension D5d); n: the DOS run's produced click (D5cR:
    -1 after the tribe page's click)"""
    x, y = i["clicks"][n] if i["clicks"] else i["click"]
    rx, ry = i["lup"]
    return [("at", t, "hmouse move %d %d" % (x, y)), ("at", t, "hmouse ldown %d %d" % (x, y)),
            ("at", t + dt, "hmouse lup %d %d" % (rx, ry))]
D_PROFILE = [("at", 5300 + 10 * j, f) for j, f in enumerate(PROFILE)]
D_CASES = [
    {"name": "d-intro-key", "ms": 12000, "dos": d_key(5000, "X"), "win": lambda i: d_key(5000, "X"),
     "rows": ["I-intro/key/core-intro"], "pend": (0, 0, 0)},
    {"name": "d-pan-key-title", "ms": 30000, "dos": d_key(25000, "X"), "win": lambda i: [],
     "rows": ["I-intro/key/core-title"], "pend": (0, 0, 0), "empty": True},
    {"name": "d-pan-n-title", "ms": 32000, "dos": d_key(25000, "N"),
     "win": lambda i: d_pair("at", 25000, "S") + d_pair("at", 25000, "Return"),
     "rows": ["I-intro/shortcut/core-title"], "pend": (0, 0, 0), "snaps": ["title-choice", "after-worldgen"]},
    {"name": "d-pan-n-intro", "ms": 12000, "dos": d_key(5000, "N"),
     "win": lambda i: d_key(5000, "N") + d_pair("sync", i["rel"][0], "S") + d_pair("sync", i["rel"][0], "Return"),
     "rows": ["I-intro/shortcut/core-intro"], "pend": (1, 1, 0), "snaps": ["title-choice", "after-worldgen"]},
    {"name": "d-pan-n-early", "ms": 12000, "dos": d_key(500, "N"),
     "win": lambda i: d_key(500, "N") + d_pair("sync", i["rel"][0], "S") + d_pair("sync", i["rel"][0], "Return"),
     "rows": ["I-intro/shortcut/core-intro"], "pend": (1, 1, 0), "snaps": ["title-choice"]},
    {"name": "d-box-t4", "ms": 12000,
     "dos": d_key(1000, "X") + d_key(3300, "Down") + d_key(3500, "Up") + d_key(3700, "Return"),
     "win": lambda i: d_key(1000, "X") + (d_key(3700, "Return") if i["rows"][3:4] ==
                                          ["I-title/return-space/core-intro"] else []) +
     d_pair("sync", i["rel"][0], "S") + d_pair("sync", i["rel"][0], "Return"),
     "rows": ["I-intro/key/core-intro", "I-title/up-down/t4", "I-title/up-down/t4",
              "I-title/return-space/core-intro|I-title/return-space/core-wait"], "pend": (1, 1, 0),
     "snaps": ["title-choice"]},
    {"name": "d-title-arrows", "ms": 32000,
     "dos": D_TITLE_X + d_key(26000, "Down") + d_key(26500, "Down") + d_key(27000, "Return"),
     "win": lambda i: d_key(26000, "Down") + d_key(26500, "Down") + d_key(27000, "Return"),
     "rows": ["I-intro/key/core-title", "I-title/up-down/core-title", "I-title/up-down/core-title",
              "I-title/return/core-title"], "pend": (0, 0, 0), "snaps": ["title-choice"]},
    {"name": "d-title-space", "ms": 32000, "dos": D_TITLE_X + d_key(26000, "Space"),
     "win": lambda i: d_key(26000, "Return"),
     "rows": ["I-intro/key/core-title", "I-title/space/core-title"], "pend": (0, 0, 0),
     "snaps": ["title-choice", "after-worldgen"]},
    {"name": "d-title-hotkey", "ms": 32000, "dos": D_TITLE_X + d_key(26000, "e") + d_key(27000, "Return"),
     "win": lambda i: d_pair("at", 26000, "P") + d_key(27000, "Return"),
     "rows": ["I-intro/key/core-title", "I-title/hotkey/core-title", "I-title/return/core-title"],
     "pend": (0, 0, 0), "snaps": ["title-choice"]},
    {"name": "d-title-noquit", "ms": 32000, "dos": D_TITLE_X + d_key(26000, "q") + d_key(27000, "Return"),
     "win": lambda i: d_key(27000, "Return"),                  # extension D5P (c): no Quit row, no quit key
     "rows": ["I-intro/key/core-title", "I-title/key", "I-title/return/core-title"],
     "pend": (0, 0, 0), "snaps": ["title-choice"],
     "check": steps_check("d-title-noquit", [("title_chosen", 0, 27000, 28000)], 0)},
    {"name": "d-title-mouse", "ms": 32000,
     "dos": D_TITLE_X + [("at", 26000, "hmouse ldown %d %d" % n_host(*BOX_ROW3)),
                         ("at", 26100, "hmouse lup %d %d" % n_host(*BOX_ROW3))],
     "win": lambda i: d_click(i) + d_pair("sync", i["rel"][0], "Return"),
     "rows": ["I-intro/key/core-title", "I-title/press", "I-title/release/core-title"], "pend": (1, 1, 0),
     "start_arg": 3, "snaps": ["title-choice"]},
    {"name": "d-birth-key", "ms": 40000, "dos": D_TITLE_X + d_key(24500, "Return") + d_key(34000, "X"),
     "win": lambda i: d_key(24500, "Return") + d_key(34000, "X"),
     "rows": ["I-intro/key/core-title", "I-title/return/core-title", "I-birth/key"], "pend": (0, 0, 0),
     "snaps": ["title-choice", "after-worldgen", "birth-end"]},
    {"name": "d-cancel-frames", "ms": 12000, "dos": d_key(5000, "N") + D_PROFILE + d_key(5800, "X"),
     "win": lambda i: d_key(5000, "N") + d_key(5800, "X"),
     "rows": ["I-intro/shortcut/core-intro"], "pend": (1, 0, 1)},
    # ---- extension D5c (C.15.4 case 9: the DOS setup pages) ----
    {"name": "d-setup-escape", "ms": 42000, "dos": D_SETUP + d_key(D_SETUP_T, "Escape"),
     "win": lambda i: D_SETUP_W + d_pair("at", D_SETUP_T, "C") + d_pair("at", D_SETUP_T, "Return"),
     "rows": D_SETUP_ROWS + ["I-setup/escape-difficulty"], "pend": (0, 0, 0),
     "snaps": ["title-choice", "after-worldgen", "birth-end"]},
    {"name": "d-setup-portrait", "ms": 42000, "dos": D_SETUP + d_press(D_SETUP_T, 50, 12 + 35 * 2 + 10),
     "win": lambda i: D_SETUP_W + d_pair("at", D_SETUP_T + 100, "P") + d_pair("at", D_SETUP_T + 100, "Return"),
     "rows": D_SETUP_ROWS + ["I-setup/press", "I-setup/portrait/core-ready"], "pend": (0, 0, 0),
     "snaps": ["birth-end"]},
    {"name": "d-setup-tribe", "ms": 46000,
     "dos": D_SETUP + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     d_key(D_SETUP_T + 4000, "Escape"),
     "win": lambda i: D_SETUP_W + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     d_click_at(i, D_SETUP_T + 4000) + d_pair("sync", i["rel"][0], "Return"),
     "rows": D_SETUP_ROWS + ["I-setup/return/core-ready", "I-setup/return/core-ready", "I-setup/escape-tribe"],
     "pend": (1, 1, 0), "start_arg": 0, "snaps": ["birth-end"]},
    {"name": "d-setup-nogoback", "ms": 44000,
     "dos": D_SETUP + d_key(D_SETUP_T, "Return") + d_press(D_SETUP_T + 2000, *SETUP_ROW5),
     "win": lambda i: D_SETUP_W + d_key(D_SETUP_T, "Return"),
     "rows": D_SETUP_ROWS + ["I-setup/return/core-ready", "I-setup/press", "I-setup/release-other"],
     "pend": (0, 0, 0), "nclicks": 0, "snaps": ["birth-end"]},
    {"name": "d-setup-bar", "ms": D_SETUP_T + 9000,
     "dos": D_SETUP + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     d_key(D_SETUP_T + 4000, "Down") + d_key(D_SETUP_T + 5000, "Up") + d_key(D_SETUP_T + 6000, "Return"),
     "win": lambda i: D_SETUP_W + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     d_clicks(i, 0, D_SETUP_T + 4000) + d_key(D_SETUP_T + 5000, "Up") + d_key(D_SETUP_T + 6000, "Return"),
     "rows": D_SETUP_ROWS + ["I-setup/return/core-ready", "I-setup/return/core-ready", "I-setup/bar-move/core-ready",
                             "I-setup/up-down/core-ready", "I-setup/return/core-ready"],
     "pend": (0, 0, 0), "nclicks": 1, "snaps": ["birth-end"]},
    {"name": "d-switch-custom", "ms": D_SETUP_T + 7000, "start": "windows",
     "dos": D_SETUP_W + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     win_click(D_SETUP_T + 4000, *TRIBE_CUSTOM) + d_key(D_SETUP_T + 4100, "Return") + d_chord(D_SETUP_T + 5000),
     "win": lambda i: D_SETUP_W + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     win_click(D_SETUP_T + 4000, *TRIBE_CUSTOM) + d_key(D_SETUP_T + 4100, "Return"),
     "rows": [], "pend": (0, 0, 0), "nclicks": 1, "snaps": ["birth-end"], "check": check_switch_custom},
    # ---- extension D5d (C.15.4 case 9: the name pages, dialog 151) ----
    {"name": "d-text-custom", "ms": D_WAIT_T,
     "dos": D_SETUP + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     d_key(D_SETUP_T + 4000, "Escape") + D_TEXT_KEYS,
     "win": lambda i: D_SETUP_W + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     d_click_at(i, D_SETUP_T + 4000) + d_pair("sync", i["rel"][0], "Return") + D_TEXT_KEYS_W,
     "rows": D_SETUP_ROWS + ["I-setup/return/core-ready", "I-setup/return/core-ready", "I-setup/escape-tribe",
                             "I-text/edit/core-ready", "I-text/edit/core-ready", "I-text/ins/core-ready",
                             "I-text/edit/core-ready", "I-text/edit/core-ready"],
     "pend": (1, 1, 0), "start_arg": 0, "snaps": ["birth-end"]},
    {"name": "d-wait-key", "ms": D_WAIT_T + 3000, "dos": D_SETUP + D_ACCEPT + d_key(D_WAIT_T, "X"),
     "win": lambda i: D_SETUP_W + d_accept_w(i) + d_key(D_WAIT_T, "X"),
     "rows": D_SETUP_ROWS + D_ACCEPT_ROWS + ["I-wait/key"], "pend": (1, 1, 0), "start_arg": 1,
     "nclicks": 1, "snaps": ["birth-end"]},
    {"name": "d-wait-click", "ms": D_WAIT_T + 3000, "dos": D_SETUP + D_ACCEPT + d_press(D_WAIT_T, *WAIT_POINT),
     "win": lambda i: D_SETUP_W + d_accept_w(i) + d_press_win(i, D_WAIT_T, n=-1),
     "rows": D_SETUP_ROWS + D_ACCEPT_ROWS + ["I-wait/press"], "pend": (1, 1, 0), "start_arg": 1,
     "nclicks": 2, "snaps": ["birth-end"]},
    # ---- extension D5e (C.15.4 case 10: Customize World) ----
    {"name": "d-custom-choices", "ms": 42000,
     "dos": D_CUSTOM + d_key(D_CUSTOM_T, "Return") + d_key(D_CUSTOM_T + 1000, "Down") +
     d_key(D_CUSTOM_T + 2000, "Return") + d_press(D_CUSTOM_T + 3000, *custom_row(2, 0)) +
     d_key(D_CUSTOM_T + 4000, "Return"),
     "win": lambda i: D_CUSTOM_W + d_clicks(i, 0, D_CUSTOM_T) + d_clicks(i, 1, D_CUSTOM_T + 1000) +
     d_clicks(i, 2, D_CUSTOM_T + 2000) + d_clicks(i, 3, D_CUSTOM_T + 3100) + d_clicks(i, 4, D_CUSTOM_T + 4000) +
     d_pair("at", D_CUSTOM_T + 4000, "Return"),
     "rows": D_CUSTOM_ROWS + ["I-custom/choose/core-ready", "I-custom/select/core-ready",
                              "I-custom/choose/core-ready", "I-custom/press", "I-custom/choose/core-ready",
                              "I-custom/choose-last/core-ready"],
     "pend": (0, 0, 0), "nclicks": 5, "snaps": ["title-choice", "after-worldgen"]},
    {"name": "d-custom-nocancel", "ms": 30000,
     "dos": D_CUSTOM + d_press(D_CUSTOM_T, *custom_row(0, 3)) + d_key(D_CUSTOM_T + 1000, "Escape"),
     "win": lambda i: D_CUSTOM_W,
     "rows": D_CUSTOM_ROWS + ["I-custom/press", "I-custom/other", "I-custom/other"], "pend": (0, 0, 0),
     "nclicks": 0, "snaps": ["title-choice"]},
    {"name": "d-custom-sync", "ms": D_CUSTOM_T + 9000,
     "dos": D_CUSTOM + d_key(D_CUSTOM_T, "Return") + d_key(D_CUSTOM_T + 1000, "Down") + d_chord(D_CUSTOM_T + 1500) +
     sum((win_click(t, *region(q, k)) for t, q, k in D_SYNC_WIN), []) + d_chord(D_CUSTOM_T + 4000) +
     d_key(D_CUSTOM_T + 5000, "Up") + d_key(D_CUSTOM_T + 6000, "Return") + d_key(D_CUSTOM_T + 7000, "Return") +
     d_chord(D_CUSTOM_T + 7500),
     "win": lambda i: D_CUSTOM_W + d_clicks(i, 0, D_CUSTOM_T) + d_clicks(i, 1, D_CUSTOM_T + 1000) +
     sum((d_clicks(i, 2 + n, t) for n, (t, _q, _k) in enumerate(D_SYNC_WIN)), []) +
     d_clicks(i, 5, D_CUSTOM_T + 5000) + d_clicks(i, 6, D_CUSTOM_T + 6000) + d_clicks(i, 7, D_CUSTOM_T + 7000),
     "rows": D_CUSTOM_ROWS + ["I-custom/choose/core-ready", "I-custom/select/core-ready",
                              "I-custom/select/core-ready", "I-custom/choose/core-ready",
                              "I-custom/choose/core-ready"],
     "pend": (0, 0, 0), "nclicks": 8, "snaps": ["title-choice"], "check": check_sync},
    {"name": "d-custom-help", "ms": 32000,
     "dos": D_CUSTOM + d_rpress(D_CUSTOM_T, *custom_row(0, 1)) + d_key(D_CUSTOM_T + 2000, "X") +
     d_key(D_CUSTOM_T + 3000, "Return"),
     "win": lambda i: D_CUSTOM_W + d_clicks(i, 0, D_CUSTOM_T) + d_pair("at", D_CUSTOM_T + 2000, "Return") +
     d_clicks(i, 1, D_CUSTOM_T + 3000),
     "rows": D_CUSTOM_ROWS + ["I-custom/help/core-ready", "I-wait/help-key", "I-custom/choose/core-ready"],
     "pend": (0, 0, 0), "nclicks": 2, "snaps": ["title-choice"]},
    # ---- extension D5K (the user's D5-6 report: the keys after a Windows-only backward transition) ----
    {"name": "d-goback-keys", "ms": D_SETUP_T + 9000,
     "dos": D_SETUP + d_key(D_SETUP_T, "Return") + d_chord(D_SETUP_T + 1000) + win_click(D_SETUP_T + 2000, *GOBACK) +
     d_chord(D_SETUP_T + 3000) + d_key(D_SETUP_T + 4000, "Down") + d_key(D_SETUP_T + 4500, "Down") +
     d_key(D_SETUP_T + 5000, "Return") + d_chord(D_SETUP_T + 6000) + d_key(D_SETUP_T + 7000, "Down") +
     d_key(D_SETUP_T + 7500, "Return"),
     "win": lambda i: D_SETUP_W + d_key(D_SETUP_T, "Return") + win_click(D_SETUP_T + 2000, *GOBACK) +
     d_key(D_SETUP_T + 4000, "Down") + d_key(D_SETUP_T + 4500, "Down") + d_key(D_SETUP_T + 5000, "Return") +
     d_key(D_SETUP_T + 7000, "Down") + d_key(D_SETUP_T + 7500, "Return"),     # D5K2: the focus on OK, keys pass
     "rows": D_SETUP_ROWS + ["I-setup/return/core-ready", "I-setup/up-down/core-ready", "I-setup/up-down/core-ready",
                             "I-setup/return/core-ready"],
     "pend": (0, 0, 0), "nclicks": 1, "snaps": ["birth-end"],
     "check": steps_check("d-goback-keys", [("setup_page", 0, D_SETUP_T + 2000, D_SETUP_T + 3000),
                                            ("setup_result", 2, D_SETUP_T + 5000, D_SETUP_T + 6000),
                                            ("setup_page", 256, D_SETUP_T + 5000, D_SETUP_T + 6000),
                                            ("setup_page", 512, D_SETUP_T + 7500, D_SETUP_T + 9000)], 3)},
    {"name": "d-goback-mirror", "ms": D_SETUP_T + 10000,
     "dos": D_SETUP + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") + d_chord(D_SETUP_T + 3000) +
     win_click(D_SETUP_T + 4000, *GOBACK) + d_chord(D_SETUP_T + 5000) + d_key(D_SETUP_T + 6000, "Down") +
     d_key(D_SETUP_T + 6500, "Return") + d_chord(D_SETUP_T + 7000) + d_key(D_SETUP_T + 8000, "Down") +
     d_key(D_SETUP_T + 8500, "Return"),
     "win": lambda i: D_SETUP_W + d_key(D_SETUP_T, "Return") + d_key(D_SETUP_T + 2000, "Return") +
     win_click(D_SETUP_T + 4000, *GOBACK) + d_key(D_SETUP_T + 6000, "Down") + d_key(D_SETUP_T + 6500, "Return") +
     d_key(D_SETUP_T + 8000, "Down") + d_key(D_SETUP_T + 8500, "Return"),
     "rows": D_SETUP_ROWS + ["I-setup/return/core-ready", "I-setup/return/core-ready", "I-setup/up-down/core-ready",
                             "I-setup/return/core-ready"],
     "pend": (0, 0, 0), "nclicks": 1, "snaps": ["birth-end"],
     "check": steps_check("d-goback-mirror", [("setup_page", 256, D_SETUP_T + 4000, D_SETUP_T + 5000),
                                              ("setup_page", 512, D_SETUP_T + 6500, D_SETUP_T + 7000),
                                              ("setup_name", 1024, D_SETUP_T + 8500, D_SETUP_T + 10000)], 3)},
    {"name": "d-custom-cancel-keys", "ms": D_CUSTOM_T + 6000,
     "dos": D_CUSTOM + d_chord(D_CUSTOM_T + 500) + win_click(D_CUSTOM_T + 1000, *CUSTOM_CANCEL) +
     d_chord(D_CUSTOM_T + 2000) + d_key(D_CUSTOM_T + 3000, "Down") + d_key(D_CUSTOM_T + 3500, "Down") +
     d_key(D_CUSTOM_T + 4000, "Return"),
     "win": lambda i: D_CUSTOM_W + win_click(D_CUSTOM_T + 1000, *CUSTOM_CANCEL) + d_key(D_CUSTOM_T + 3000, "Down") +
     d_key(D_CUSTOM_T + 3500, "Down") + d_key(D_CUSTOM_T + 4000, "Return"),
     "rows": D_CUSTOM_ROWS + ["I-title/up-down/core-title", "I-title/up-down/core-title", "I-title/return/core-title"],
     "pend": (0, 0, 0), "nclicks": 1, "snaps": ["title-choice"],
     "check": checks(steps_check("d-custom-cancel-keys", [("title_chosen", 2, D_CUSTOM_T + 4000, D_CUSTOM_T + 5000)],
                                 2),
                     title_return("d-custom-cancel-keys", D_CUSTOM_T + 1000, D_CUSTOM_T + 2000, 1, 1, 24500,
                                  D_CUSTOM_T + 2000, D_CUSTOM_T + 3000))},
    # ---- extension D5K2 (the user's direction of 2026-10-16 11:12: the Windows keys after the Windows Go Back) ----
    {"name": "d-goback-winkeys", "ms": D_SETUP_T + 9000,
     "dos": D_SETUP + d_key(D_SETUP_T, "Return") + d_chord(D_SETUP_T + 1000) + win_click(D_SETUP_T + 2000, *GOBACK) +
     d_key(D_SETUP_T + 4000, "Down") + d_key(D_SETUP_T + 4500, "Down") + d_key(D_SETUP_T + 5000, "Return") +
     d_key(D_SETUP_T + 7000, "Down") + d_key(D_SETUP_T + 7500, "Return"),
     "win": lambda i: D_SETUP_W + d_key(D_SETUP_T, "Return") + win_click(D_SETUP_T + 2000, *GOBACK) +
     d_key(D_SETUP_T + 4000, "Down") + d_key(D_SETUP_T + 4500, "Down") + d_key(D_SETUP_T + 5000, "Return") +
     d_key(D_SETUP_T + 7000, "Down") + d_key(D_SETUP_T + 7500, "Return"),
     "rows": D_SETUP_ROWS + ["I-setup/return/core-ready"],
     "pend": (0, 0, 0), "nclicks": 1, "snaps": ["birth-end"],
     "check": steps_check("d-goback-winkeys", [("setup_page", 0, D_SETUP_T + 2000, D_SETUP_T + 3000),
                                               ("setup_result", 2, D_SETUP_T + 5000, D_SETUP_T + 6000),
                                               ("setup_page", 256, D_SETUP_T + 5000, D_SETUP_T + 6000),
                                               ("setup_page", 512, D_SETUP_T + 7500, D_SETUP_T + 9000)], 1)},
    # ---- extension D5f (decision 7: the Hall of Fame, a cancelled Load) ----
    {"name": "d-fame-key", "ms": 32000, "dos": D_FAME + d_key(D_FAME_T, "X"),
     "win": lambda i: D_FAME_W + d_key(D_FAME_T, "X"),
     "rows": D_CUSTOM_ROWS + ["I-wait/fame-key"], "pend": (0, 0, 0), "snaps": ["title-choice"],
     "check": title_return("d-fame-key", D_FAME_T, 32000, None, 0, 24500, D_FAME_T, 32000)},   # D5P
    {"name": "d-fame-click", "ms": 32000, "dos": D_FAME + d_press(D_FAME_T, *WAIT_POINT),
     "win": lambda i: D_FAME_W + d_press_win(i, D_FAME_T),
     "rows": D_CUSTOM_ROWS + ["I-wait/fame-press"], "pend": (0, 0, 0), "nclicks": 1, "snaps": ["title-choice"]},
    {"name": "d-load-cancel", "ms": 30000, "dos": D_LOAD, "win": lambda i: D_LOAD_W,
     "rows": D_CUSTOM_ROWS, "pend": (0, 0, 0), "snaps": ["title-choice"]},
    # ---- extension D5P (the DOS view after a return to the title menu; no Quit in the DOS title) ----
    {"name": "d-custom-cancel-winstart", "ms": D_CUSTOM_T + 6000, "start": "windows",
     "dos": D_CUSTOM_W + win_click(D_CUSTOM_T + 1000, *CUSTOM_CANCEL) + d_chord(D_CUSTOM_T + 2000) +
     d_key(D_CUSTOM_T + 3000, "Down") + d_key(D_CUSTOM_T + 3500, "Down") + d_key(D_CUSTOM_T + 4000, "Return"),
     "win": lambda i: D_CUSTOM_W + win_click(D_CUSTOM_T + 1000, *CUSTOM_CANCEL) + d_key(D_CUSTOM_T + 3000, "Down") +
     d_key(D_CUSTOM_T + 3500, "Down") + d_key(D_CUSTOM_T + 4000, "Return"),
     "rows": ["I-title/up-down/core-title", "I-title/up-down/core-title", "I-title/return/core-title"],
     "pend": (0, 0, 0), "nclicks": 1, "snaps": ["title-choice"],
     "check": checks(steps_check("d-custom-cancel-winstart",
                                 [("title_chosen", 2, D_CUSTOM_T + 4000, D_CUSTOM_T + 5000)], 1),
                     title_return("d-custom-cancel-winstart", D_CUSTOM_T + 1000, D_CUSTOM_T + 2000, 0, 1, 24500,
                                  D_CUSTOM_T + 2000, D_CUSTOM_T + 3000, ref="d-custom-cancel-keys-dos"))},
    {"name": "d-fame-win", "ms": 32000,
     "dos": D_FAME + d_chord(D_FAME_T - 1000) + d_key(D_FAME_T, "X") + d_chord(D_FAME_T + 1000) +
     d_key(D_FAME_T + 2500, "Return"),
     "win": lambda i: D_FAME_W + d_key(D_FAME_T, "X") + d_key(D_FAME_T + 2500, "Return"),
     "rows": D_CUSTOM_ROWS + ["I-title/return/core-title"], "pend": (0, 0, 0), "snaps": ["title-choice"],
     "check": checks(steps_check("d-fame-win", [("fame", -1, 25000, 26000),
                                                ("title_chosen", 0, D_FAME_T + 2500, D_FAME_T + 3500)], 2),
                     title_return("d-fame-win", D_FAME_T, D_FAME_T + 1000, 1, 1, 24500, D_FAME_T + 1000,
                                  D_FAME_T + 2500))},
    {"name": "d-load-win", "ms": 32000, "dos": D_LOAD + d_chord(D_FAME_T) + d_key(D_FAME_T + 1500, "Return"),
     "dos_opts": ["--slot-input", "switch"],
     "win": lambda i: D_LOAD_W + d_key(D_FAME_T + 1500, "Return"),
     "rows": D_CUSTOM_ROWS + ["I-title/return/core-title"], "pend": (0, 0, 0), "snaps": ["title-choice"],
     "check": checks(steps_check("d-load-win", [("title_chosen", 0, D_FAME_T + 1500, D_FAME_T + 2500)], 2),
                     title_return("d-load-win", 25000, D_FAME_T, 1, 1, 24500, D_FAME_T, D_FAME_T + 1500))},
    {"name": "d-load-escape", "ms": 30000, "dos": D_LOAD, "dos_opts": ["--slot-input", "escape"],
     "win": lambda i: D_LOAD_W,
     "rows": D_CUSTOM_ROWS, "pend": (0, 0, 0), "snaps": ["title-choice"],
     "check": title_return("d-load-escape", 25000, 30000, None, 0, 24500, 25000, 30000)},
    {"name": "d-title-winquit", "ms": 30000,
     "dos": D_TITLE_X + d_chord(24000) + d_pair("at", 24500, "Q") + d_chord(25000) + d_key(26000, "Return") +
     d_key(26500, "Up") + d_key(27000, "Return"),
     "win": lambda i: d_pair("at", 24500, "Q") + d_key(26500, "Up") + d_key(27000, "Return"),
     "rows": ["I-intro/key/core-title", "I-title/key", "I-title/up-down/core-title", "I-title/return/core-title"],
     "pend": (0, 0, 0), "snaps": ["title-choice"],
     "check": steps_check("d-title-winquit", [("title_row", -1, 24500, 25000),
                                              ("title_chosen", 4, 27000, 28000)], 2)},
]


def d_write(path, lines, title):
    """the host-input file: the `at` lines in time order, then the `sync` lines in sync order (each stable:
    equal ones keep their order, as the harness does)"""
    at = sorted([l for l in lines if l[0] == "at"], key=lambda l: l[1])
    sy = sorted([l for l in lines if l[0] == "sync"], key=lambda l: l[1])
    text = ["# ext_adapt.py: %s (C.15.4)" % title] + ["%s %d %s" % l for l in at + sy]
    path.write_text("\n".join(text) + "\n", encoding="utf-8")


def adapt_log(out):
    """adapt.log -> [{"kind": its first word, name: value}]"""
    path = out / "adapt.log"
    rows = []
    if path.is_file():
        for l in path.read_text(encoding="utf-8").splitlines():
            p = l.split()
            if p:
                d = {"kind": p[0]}
                for k in range(1, len(p) - 1, 2):
                    d[p[k]] = p[k + 1]
                rows.append(d)
    return rows


def d_info(out, tr):
    """what the Windows form needs from the DOS run, and its checks"""
    ad = adapt_log(out)
    end = next((d for d in ad if d["kind"] == "end"), {})
    clicks = [(int(w[10]), int(w[12])) for w in (l.split() for l in (tr or {}).get("coreinput", []))
              if len(w) >= 13 and w[4] == "0201"]
    lups = [(int(w[10]), int(w[12])) for w in (l.split() for l in (tr or {}).get("coreinput", []))
            if len(w) >= 13 and w[4] == "0202"]          # extension D5d: where the releases went
    st_us = [int(d["virtual_us"]) for d in ad if d["kind"] == "start"]
    rel_us = [int(d["virtual_us"]) for d in ad if d["kind"] == "release"]
    return {"rows": [d.get("row") for d in ad if d["kind"] == "decide"],
            "rel": [int(d["sync"]) for d in ad if d["kind"] == "release"],
            "wait": [r - s for s, r in zip(st_us, rel_us)],
            "start_args": [int(d.get("arg", "-1")) for d in ad if d["kind"] == "start"],
            "cancels": [d.get("why") for d in ad if d["kind"] == "cancel"],
            "end": end, "click": clicks[0] if clicks else (0, 0), "lup": lups[-1] if lups else (0, 0),
            "clicks": clicks}                     # extension D5e: every produced click, in order


def rows_match(got, want):
    return len(got) == len(want) and all(g in w.split("|") for g, w in zip(got, want))


def d4c2_runs(variant, report):
    """extension D4c2's DOS-form pairs (C.15.4)"""
    def run_one(job):
        case, form, path = job
        start = case.get("start", "dos") if form == "dos" else "windows"   # D5cR: a Windows-start switching run
        out, rc = execute(variant, "%s-%s" % (case["name"], form), path, case["ms"],
                          D_CHECKPOINTS + ["--graphics", start] + (["--presented", "1"] if "check" in case else []) +
                          (case.get("dos_opts", []) if form == "dos" else []))    # extension D5P: --slot-input
        return case["name"], form, out, rc

    jobs = []
    for case in D_CASES:
        path = WORK / ("%s-dos.hostinput" % case["name"])
        d_write(path, case["dos"], case["name"] + " in DOS form")
        jobs.append((case, "dos", path))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        dos = {name: (out, rc) for name, _f, out, rc in ex.map(run_one, jobs)}
    jobs = []
    infos = {}
    for case in D_CASES:
        out, rc = dos[case["name"]]
        tr = trace(out)
        info = d_info(out, tr)
        infos[case["name"]] = (info, tr, out, rc)
        try:
            lines = case["win"](info)
        except IndexError:
            report(False, "%s: the DOS-form run released nothing to pair (adapt.log: %s)" % (
                case["name"], " ".join(info["rows"]) or "no decision"))
            continue
        path = WORK / ("%s-win.hostinput" % case["name"])
        d_write(path, lines, case["name"] + " in Windows form")
        jobs.append((case, "win", path))
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        win = {name: (out, rc) for name, _f, out, rc in ex.map(run_one, jobs)}
    for case in D_CASES:
        name = case["name"]
        info, a, dos_out, rc_dos = infos[name]
        e = info["end"]
        counts = (int(e.get("starts", -1)), int(e.get("releases", -1)), int(e.get("cancel_action", -1)))
        ok = rows_match(info["rows"], case["rows"]) and counts == case["pend"] and \
            all(e.get(k) == "0" for k in ("refused", "cancel_timeout", "cancel_state", "cancel_overflow"))
        if "start_arg" in case:
            ok = ok and info["start_args"] == [case["start_arg"]]
        if "nclicks" in case:                     # extension D5e: the produced clicks
            ok = ok and len(info["clicks"]) == case["nclicks"]
        ok = ok and all(0 <= w <= PEND_LIMIT_US for w in info["wait"])
        report(ok, "%s: the DOS-form run's decisions %s; pending translations: starts %d releases %d cancelled "
               "by a user action %d%s%s" % (name, " ".join(info["rows"]) or "(none)", counts[0], counts[1], counts[2],
                                           "; the queued step's item %s" % info["start_args"]
                                           if "start_arg" in case else "",
                                           "; released %s after the action (limit %.0f s)" % (
                                               ", ".join("%.6f s" % (w / 1e6) for w in info["wait"]),
                                               PEND_LIMIT_US / 1e6) if info["wait"] else ""))
        if name not in win:
            continue
        b = trace(win[name][0])
        rc_win = win[name][1]
        if a is None or b is None:
            report(False, "%s: run.log, events.log or coreinput.log missing (exit %d, %d)" % (name, rc_dos, rc_win))
            continue
        diff = first_difference(a, b)
        empty = case.get("empty", False)
        report(diff is None and rc_dos == rc_win and (len(a["coreinput"]) == 0) == empty,
               "%s equals its Windows-form pair (coreinput %d, frames %d, snapshot/result %d, events %d; exit %d)%s" % (
                   name, len(a["coreinput"]), len(a["frames"]), len(a["state"]), len(a["events"]), rc_dos,
                   "" if diff is None else ": first difference " + diff))
        for ok_c, text_c in (case["check"](dos_out, win[name][0], info) if "check" in case else []):
            report(ok_c, text_c)              # extension D5cR / D5eR: the switching runs' own checks
        snaps = case.get("snaps", [])
        if snaps or "result" in case:
            missing = [s for s in snaps for out in (dos_out, win[name][0]) if not (out / (s + ".snap")).is_file()]
            res = [l.split()[1] for l in a["state"] if l.startswith("result ")]
            report(not missing and ("result" not in case or res == [case["result"]]),
                   "%s: both reached %s%s" % (name, ", ".join(snaps) or "-",
                                              "; result %s" % (res[0] if res else "none") if "result" in case else ""))


def main():
    global D7_REPRESENTATIVE
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "Release") else "Checked"
    if argv == ["--representative"]:            # extension D7o (decision 13)
        D7_REPRESENTATIVE = True
        argv = []
    if argv:
        print(__doc__)
        return 2
    if not (DOSDATA / "CIV.EXE").exists():
        print("ext_adapt.py: build\\dosdata\\CIV.EXE missing")
        return 2
    script, ms, extra = s3_row()
    lines = host_form(script)
    WORK.mkdir(parents=True, exist_ok=True)
    plain_in = WORK / "s3-host.hostinput"
    chord_in = WORK / "s3-host-chords.hostinput"
    write_input(plain_in, lines, [])
    chord_nums = write_input(chord_in, lines, CHORDS)
    plain, rc_plain = execute(variant, "plain", plain_in, ms, extra)
    chords, rc_chords = execute(variant, "chords", chord_in, ms, extra)
    failed = 0
    n = 0

    def report(ok, text):
        nonlocal failed, n
        n += 1
        print(("PASS " if ok else "FAIL ") + text)
        if not ok:
            failed += 1

    a = trace(plain)
    b = trace(chords)
    report(a is not None and b is not None, "both runs wrote run.log, events.log and coreinput.log "
           "(exit %d, %d)" % (rc_plain, rc_chords))
    if a is not None and b is not None:
        diff = first_difference(a, b)
        report(diff is None and rc_plain == rc_chords,
               "the chord run equals the plain run (coreinput %d, frames %d, snapshot/result %d, "
               "events %d; exit %d)%s" % (len(b["coreinput"]), len(b["frames"]), len(b["state"]),
                                          len(b["events"]), rc_chords,
                                          "" if diff is None else ": first difference " + diff))
        report(len(a["coreinput"]) > 0, "the plain run posted its input through the syncs (%d "
               "messages)" % len(a["coreinput"]))
    for name, out in (("plain", plain), ("chords", chords)):
        missing = [c for c in CHECKPOINTS if not (out / (c + ".snap")).is_file()]
        report(not missing, "%s: S3's checkpoints reached (%d)%s" % (
            name, len(CHECKPOINTS), "" if not missing else ": missing " + ", ".join(missing)))
        snap = out / "after-setup.snap"
        report(snap.is_file() and b"Augustus" in snap.read_bytes(),
               "%s: the after-setup snapshot holds the typed leader name" % name)
    rows = host_rows(chords)
    want_profile = sum(1 for _t, c in CHORDS if c is PROFILE)
    want_full = sum(1 for _t, c in CHORDS if c is FULL)
    chord_rows = [r for r in rows if r[0] in chord_nums]
    script_rows = [r for r in rows if r[0] not in chord_nums]
    profile = sum(1 for r in chord_rows if r[3] == "profile")
    full = sum(1 for r in chord_rows if r[3] == "fullscreen")
    report(len(chord_rows) == len(chord_nums) and len(script_rows) == len(lines) and
           profile == want_profile and full == want_full and
           all(r[3] == "none" for r in script_rows),
           "chords: hostinput.log %d chord lines, %d script lines, cmd profile %d, cmd fullscreen %d" % (
               len(chord_rows), len(script_rows), profile, full))
    busy = [r for r in chord_rows if r[2] != 0]
    report(not busy and all(r[2] >= 1 for r in script_rows),
           "chords: no chord line put an event into the ring; every script line did%s" % (
               "" if not busy else " (line %d: %d events)" % (busy[0][0], busy[0][2])))
    plain_rows = host_rows(plain)
    report(len(plain_rows) == len(lines) and all(r[2] >= 1 for r in plain_rows),
           "plain: every host line (%d) put its event into the ring" % len(plain_rows))
    c = end_counts(chords)
    report(c.get("refused", -1) == 0 and c.get("switches", 0) >= 1 and c.get("replaced", -1) == 0 and
           c.get("switches", 0) + c.get("pending", 0) + c.get("withdrawn", 0) == c.get("requests", -1)
           and c.get("requests", 0) + c.get("withdrawn", 0) == want_profile,
           "chords: profiles.log %s" % " ".join("%s %d" % kv for kv in c.items()))
    m_runs(variant, lines, ms, extra, a, report)
    d4c2_runs(variant, report)
    d6f_runs(variant, lines, extra, report)     # extension D6f
    d6fs_runs(variant, lines, extra, report)    # extension D6fS-a
    d6fsb_runs(variant, lines, extra, report)   # extension D6fS-b
    d6fsc_runs(variant, lines, extra, report)   # extension D6fSc
    d7a_runs(variant, lines, extra, report)              # extension D7a
    d7b_runs(variant, lines, extra, report)              # extension D7b
    d7c_runs(variant, lines, extra, report)              # extension D7c
    d7j_runs(variant, report)                            # extension D7j
    d7d_runs(variant, lines, extra, report)              # extension D7d
    d7e_runs(variant, lines, extra, report)              # extension D7e
    d7l_runs(variant, report)                            # extension D7l
    d7m_runs(variant, report)                            # extension D7m
    d7k_runs(variant, report)                            # extension D7k
    d7f_runs(variant, lines, extra, report)              # extension D7f
    d7g_runs(variant, report)                            # extension D7g (after D7f: d7f-buy's DOS run is read)
    d7n_runs(variant, report)                            # extension D7n
    d7h_runs(variant, report)                            # extension D7h
    d7i_runs(variant, report)                            # extension D7i
    d7h2_runs(variant, report)                           # extension D7h2
    d7g2_runs(variant, lines, extra, report)             # extension D7g2
    print("EXT_ADAPT_OK checks %d" % n if failed == 0 else "EXT_ADAPT_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
