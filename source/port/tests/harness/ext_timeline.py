"""ext_timeline.py - the DOS timelines in harness runs (claude/port/docs/verify/ext-d1-draft-C.md C.15.3,
7.7; extensions D4b2b1, D4b2b2, D4b3): the DOS profile's intro, title box and Birth run on the game's
virtual time.

    C:/Python314/python -B ext_timeline.py [Checked] [--record] [--group base|bs] [--exe HARNESS] [--root DIR]
                                           [--port DIR] [--representative]

Runs (headless; --dos-data build\\dosdata --profile-samples 100 --presented 1):
  start   S1 (no input, 75,000 ms) --graphics dos (the DOS profile visible all along), --dos-watch of the
          golden frames and of four frames inside the burn run's gap
  switch  S1 --switch-every 997 (the profiles toggled every 997 ms from the Windows start)
  key     a base `key` line at 10 s (keydown and keyup of Space), 20,000 ms, --graphics dos
  burn    S1 with `at 20000 burn 3000` (a long CPU-bound gap: the clock advances 3 s with no tick), 30,000
          ms, --graphics dos, --dos-watch of the four gap frames
  birth   p4-birth (scenarios.py sc_birth: Enter at 22 s takes Start a New Game; no key: the core's Birth
          movie plays to its end at about 198 s), 205,000 ms, --graphics dos, --dos-birth-watch of the Birth
          golden frames (D4b3)
  birth_switch  the same with --switch-every 997 (D4b3)
  birth_skip    new-game.script's start (Enter at 22 s, the Birth skip key at 24 s), 30,000 ms, --graphics
          dos (D4b3)
Checks on `start` (C.15.3 row `start`):
  1. timeline.log (the harness writes it whenever the DOS profile is registered) has one intro start,
     and its t0 equals the logged probe time of CreateSequencePlayer 10B0:008A entry with ra 11E0:00A5
     (C.6.1);
  2. the intro's steps fall on the frames of C.6.3 exactly (no key): the 24 credit lines (args 1..24),
     the 5 clears, the ends of loops A and B, strips 0 and 79 of the reveal, the dissolve, the show and
     the hand-over; each at the instant t0 + pdos_frame_us(F) (M1: frames of 17,024 PIT clocks);
     durations are compared in frames, seconds are only reported;
  3. the DOS view shows the intro: the DOS samples differ from the Windows ones during it, the shows of
     the DOS profile after t0 are its 320x200 N frame, and after the hand-over the DOS samples hold one
     frame: the title box (the watched frame 4766);
  4. the title box (C.7.1, D4b2b2): one `title_box` step at the hand-over (frame 4766, its instant), row 0
     (the core waits at its title MenuZ from about 21 s: its selection 0);
  5. the model goldens (C-9, labelled "DOS listing (model)"): the DOS frame hashes at t0 + pdos_frame_us(k)
     for k = 54, 1,952, 4,040, 4,120, 4,620, 4,766 (--dos-watch) equal tests/harness/ext-timeline-golden.txt
     (hashes only; --record writes it).
Checks on `key` (C.15.3 row 2): the core's skip probe (SetGameCursor ra 11E0:08D7) is the DOS key: loop A
ends at its first key test after the probe's instant (frames floor(21(x - 1)/4) ticks, M7), and the title
box is drawn 146 frames later (the dissolve, M10) at that frame's instant, then held.
Checks on `burn` (C.15.3 row 6, T6): the gap is logged (run.log `burn virtual_us A to B`, 3 s); no DOS sample
and no show inside it; the four watched frames inside the gap hash as in `start` (the timeline catches up
exactly); the intro's steps equal `start`'s up to the run's end; the first DOS sample after the gap differs
from the last before it.
Check on `switch` (T2, C.5.6): its DOS samples equal the `start` run's (the hidden profile advances at
every tick), it switched at least once; and both runs' core outputs (run.log `frame`, `snapshot`,
`result` lines and events.log) are equal (P0).
Checks on `birth` (C.15.3 row `birth`, D4b3; Birth's steps are sequence 2, the post-Birth timeline's 3):
  1. one Birth start, its t0 = the logged probe time of SeekSequence 10B0:005B entry with ra 11E0:01AA
     (C.8.1), after the intro's end;
  2. the event frames against the schedule (C.8.2, C.8.3, M7, M12): each event's duration from its waits
     (a text line 20 frames, 15 without the dim from the 40th line; a picture 96 more, +1 for the session's
     first fade), the dim exactly while fewer than 40 lines were shown, and each next event at
     max(the due step, the tune frame + tick_frame(due)); the schedule's values themselves (BIRTH_SCHEDULE,
     the clamp) are test_timeline's (the store is not read here);
  3. the T4 hand-over after the story (C.8.7): wait(180) after the end of the file, the post-Birth steps
     (5-step fade, 30 frames) and R:01A8:087C before the core's Birth end (DestroySequencePlayer ra
     11E0:01E8), which then starts no post-Birth timeline; the Birth view shows the 320x200 N frame from
     Birth's start to the core's setup (RunNewGameSetup entry); extension D5c: the DOS setup page (step
     `setup_page`, page 0 row 0) at the hand-over's frame, presented from there, and every show after the
     core's setup is still the 320x200 N frame (the setup page, which may not change before the run's end;
     before D5c the first was the A frame);
  4. the Birth model goldens (C-9, "DOS listing (model)"): the DOS frame hashes at t0 + pdos_frame_us(k) of
     Birth for k in BIRTH_GOLD (--dos-birth-watch) equal ext-timeline-golden.txt (`bgolden` lines).
Check on `birth_switch` (T2): its DOS samples equal the `birth` run's; the core outputs are equal (P0).
Checks on `birth_skip` (C.8.4, C.8.7, C.8.8): the core's Birth skip (SetGameCursor ra 11E0:094E) and its
Birth end (DestroySequencePlayer ra 11E0:01E8) come before the DOS story's end; at the Birth end DOS Birth
is abandoned (sequence 2 `abandon` at its instant, unless the DOS skip at its next due event came first)
and the post-Birth steps run from that instant (sequence 3, the hand-over 30 frames later); the shows
during them are the N frame, and (extension D5c) the DOS setup page's N frame after them with the core at its
setup (step `setup_page` at the hand-over; before D5c the A frame).
The host-input run (C.15.3 row 5, 7.8 mode; extension D4c2): hostkey runs --host-input lines (the DOS filter
stage at the game's input-taking syncs, W16_TIMING_SCRIPT) with --graphics dos and --core-input-log 1, 12,000 ms:
a DOS key (X) at 1 s, Down at 3.3 s and Up at 3.5 s on the DOS title box, Return at 3.7 s.  The key is at 1 s,
not 5 s: on the model a key at 5 s ends the DOS dissolve (7.13 s) after the core's title MenuZ is entered (6.87
s), so T4 would not be shown; at 1 s the box comes at 3.12 s and the core's MenuZ at 4.12 s.  Checks:
  1. view action source 2 (C.6.4): the key is decided by the filter (adapt.log `decide`, row
     I-intro/key/core-intro) and the DOS loop A ends at its first key test after the decision's instant
     (frames floor(21(x - 1)/4) ticks, M7), before the core's skip probe (SetGameCursor ra 11E0:08D7); the
     title box 146 frames later (M10);
  2. T5: the core receives the key (coreinput.log WM_KEYDOWN 58h at the decision's time) as its skip (the
     probe follows);
  3. T4: the box is drawn before the core's title MenuZ is entered; Down and Up are consumed (row
     I-title/up-down/t4) and move the box's own row to 1 and back to 0 (title_row steps at their instants);
  4. I4 (C.13): Return on the box starts a pending translation (I-title/return-space/core-intro or core-wait)
     whose one step is released at a sync after the core's MenuZ is entered: S and Return (adapt.log
     `release` with its four events, coreinput.log the same four posts at the release's time); the core
     chooses item 0 (MenuZ exit ra 11E0:0729 after the release, title_chosen arg 0) and starts Birth;
     adapt.log `end`: one start, one release, one done, no cancellation.
The Customize run (extension D5e; SCENES 7.4, C.12.7): custom runs --host-input lines with --graphics dos and
--core-input-log 1, 20,000 ms: X at 1 s (the DOS intro ended early, as hostkey), the title box's hotkey c at 5 s and
Return at 5.5 s (Customize World), then Return at 8, 9, 10 and 11 s on the four questions.  Checks:
  1. the title choice (title_chosen arg 3), then one Customize start (sequence 3 `custom`, R:01A8:0591) at its
     instant or later (dialog 143's open); the picture (`custom_pic` R:01A8:0611) and the pointer (`pointer`
     R:01A8:0619) at frame 31 of its grid (the 5-step fade, 30 frames, M5, and one more for the session's first
     fade, M4; "DOS listing (model)"), at t0 + pdos_frame_us(31); the first question's box (`custom_box` arg 0,
     R:01A8:064F) at a sync at or after it;
  2. the four Returns decided by I-custom/choose/core-ready (three) and I-custom/choose-last/core-ready, each
     followed at its instant by `custom_next` (args 0..3, R:0238:0008) and the next question's box (args 1..3);
     `custom_end` (R:01A8:078E) after the last, then the core's Birth (SeekSequence enter ra 11E0:01AA);
  3. every show from the title choice to the run's end is the 320x200 N frame (no A frame between the title, the
     transition, the questions and Birth).
The palace run (extension D7j; SCENES-PLAY 7.8, BRIEF-d7.md decision 3): palace runs --host-input lines with
--graphics dos and --core-input-log 1, 41,000 ms, from an edited copy of build/gamedata's CAE3540B.SAV with
aliveCivsMask 3 (scenarios.py's CONQUEST.SAV, ext_adapt.py's d7j pair) seeded as PALACE.SAV and answered to the Open
dialog: X at 22 s (the DOS intro ended early), the title box's hotkey l and Return (Load a Saved Game), Space at 27.5,
28.5, 29.5 and 30.5 s (turn 23's units: the palace improvement follows), Return on the KING box at 32.5 s, the key 1
at 34.5 s (section 1, snapped to 3 by the core's rule) and at 36.5 s (style 0), Space at 37.5 s during the reveal and
Space at 39.5 s in the last wait.  Checks:
  1. the palace's steps (sequence 1): `palace` (O17:0000, row 124), `palace_prompt`, `palace_choice` 3 at the first
     key's decision (I-palace/key), `palace_preview` 1, `palace_style` 0 at the second's (I-palace/key);
  2. the reveal G#10(1, 20) (TX, sequence 4, DOS listing (model)): `palace_reveal` frame 0 at the style's instant,
     `palace_reveal_end` at frame 146 (M10) at its instant t0 + pdos_frame_us(146); the key during it consumed
     (I-palace/busy: DOS flushes the keys, R:0403:4545) and the reveal not cut short;
  3. the end and the return (decision 3): the last Space decided by I-palace/wait-key, `palace_end` (O17:07DC, exit
     kind 1) at its instant, the return trigger `return` (R:0238:1B44, kind 1) at the same instant and
     `return_fade_end` at frame 30 (R:0000:04AA's 5 steps, M5) at its instant;
  4. the shows: the 320x200 N frame from the palace's start to its end, the A frame after it.
The palace view run (extension D7j; SCENES-PLAY 7.8 "The palace view"): palace_view, the same save and options, 31,000
ms: X, l and Return as palace, a click at host (80, 162) at 27 s (the Status window's top, where the DOS panel draws
the sky and the mini palace at 2x, inside the core's palace rectangle GetStatusPalaceRect 1218:0956: WdwStatusProc
opens OpenPalaceView 1218:0225), Space at 29.5 s.  Checks: the click passed (I-play/press) opens the view
(`palace`, R:0403:0796, row 104) after it with no improvement step; the Space decided by I-palace/wait-key ends it
(`palace_end`, R:0403:0826, exit kind 1, at the palace window's destruction in ClosePalaceView, within 50 ms of the
decision), the return from black (R:0238:1B44) there and its fade's end at frame 30; the 320x200 N frame from the
view's start to its end, the A frame after it.
The spaceship run (extension D7l; SCENES-PLAY 7.16, BRIEF-d7.md decision 3): space runs --host-input lines with
--graphics dos and --core-input-log 1, 38,000 ms, from an edited copy of build/gamedata's CAE3540B.SAV with
spaceshipFlags |= 200h (civ 1 has started a ship; scenarios.py's SHIP.SAV) seeded as SHIP.SAV and answered to the Open
dialog: X, l and Return as palace, World > Spaceships (Alt+W, s) at 28 s, Return on "Which nation?" at 31 s, Space at
34 s on the spaceship screen (extension D6fS-b: in the DOS graphics Alt+W opens the DOS WORLD box and s only
highlights its SpaceShips row, R:1D05:03FD, so Return at 29 s chooses it).  Checks:
  1. the screen's open (sequence 1 `space`, O18:0000, arg the opener's row 78) and, at its instant on the screen's own
     timeline (sequence 3), the five slots' rates (`space_slot` 30, 11, 20, 8, 150: O18:00D0..0140), their
     `cycle_setup` (slots 1..5) and `cycle_start` (O18:0157);
  2. the end (decision 3): the Space decided by I-space/end (a click in the spaceship window), `space_end`
     (O18:016D, exit kind 1) within 50 ms of the decision with the five `cycle_stop` steps (O18:0192) at its instant,
     the return trigger `return` (R:0238:1B44, kind 1) at the same instant and `return_fade_end` at frame 30;
  3. the shows: the 320x200 N frame from the screen's open to its end, the A frame after it.
The conquest run (extension D7n; SCENES-PLAY 7.17, BRIEF-d7.md unit D7n): conquest runs --host-input lines with
--graphics windows and --core-input-log 1, 61,500 ms, from an edited copy of build/gamedata's CAE3540B.SAV
(aliveCivsMask 3, and the replay log's two 0Dh events with the human as the destroyer, the second's victim 3:
ext_adapt.py's d7n pair) seeded as CONQUEST.SAV and answered to the Open dialog: the Windows title's L and Return,
turn 23's units, the palace improvement by keys (Return, 1, 1, Space), the profile chord at 39.5 s, Space at 41.5 s
(the conqueror ending opens) and at 60 s (its wait).  Checks:
  1. the ending's open (sequence 1 `report`, O9:0DDE, row 114) after the chord;
  2. each conquered leader (O9:0F79, sequence 3, DOS listing (model)) on its own grid from `conq_leader` (frame 0,
     the core's ShowConqueredCivLeader entry; portraits 13 and 11): the fade to black R:0000:04AA(5) (`fade`
     O9:1079 arg 5) at frame 0, `conq_head` at frame 30 (M5), the fade-in (`fade` O9:124C arg 8) there and
     `conq_trophy` at frame 78 (48 frames; places 0 and 6) at their instants t0 + pdos_frame_us(F); the dissolve
     G#10(1, 1Eh) (`conq_dissolve` at the core's whole background, frame F) shown whole (`conq_shown`) at frame
     F + 219 (M10) at its instant;
  3. `conq_final` (O9:0E5B, 2 trophies) after the second leader, the end (`report_end`, exit kind 1) at the last
     Space; the 320x200 N frame from the ending's open to its end.
The discovery run (extension D7i; SCENES-PLAY 7.11, BRIEF-d7.md unit D7i): discovery runs --host-input lines with
--graphics dos and --core-input-log 1, 37,000 ms, from an edited copy of build/gamedata's CAE3540B.SAV (ext_adapt.py's
d7i-disc edits: civ 2 out, civResearchProgress[1] 4000h, Chieftain) seeded as DISCOVER.SAV: X at 22 s, the title box's
Load, turn 23's units (Space at 28..31 s; turn 24's first city pass completes the research: dialog 146), Space at
36 s.  Checks: the open (sequence 3 `news`, R:0ADE:1584, row 23, frame 0); the fade (`fade` R:0ADE:198C arg 30) from
frame 0 at the open and `disc_faded` at frame 180 (30 steps x 6, M5) at t0 + pdos_frame_us(180); the end
(`news_end`, exit kind 0) at the key; the 320x200 N frame from the open to its end, then the advance's DOS
Civilopedia page (extension D7h: sequence 1 `pedia_page` O8:062A at the end, the N frame kept).
Extension D7o (BRIEF-d7.md decision 13): --representative (test.cmd checked) runs one D7 entry per scene family:
palace (not palace_view), space, conquest and discovery; without it every entry runs (D7o's full runs, the gate record).

The Birth synchronisation (extension BS3; docs/verify/BRIEF-bs.md 5.2 tests 4..6), `--group bs` (the default
group `base` is the runs above, unchanged).  Runs (`bs_birth` is p4-birth's script, the Windows profile visible):
  bs_ref        205,000 ms, no --birth-sync (the native Windows Birth: the reference)
  bs            the same with --birth-sync 1 and --dos-birth-watch of BS_GOLD
  bs_switch     --birth-sync 1 --switch-every 997
  bs_skip       Enter at 22 s, a player's key (Enter) at 30 s, 40,000 ms, --birth-sync 1
  bs_skip_off   the same without --birth-sync
Checks on `bs` (test 4; the `bs` lines of timeline.log, pbs_view.h):
  1. one `bs start` at the probe time of SeekSequence ra 11E0:01AA (DOS Birth's t0), its table: 8 SwapAndShow
     frames, 8 FadeOuts, 44 texts in order, the end; `bs show` there, `bs end` at the core's Birth end
     (DestroySequencePlayer ra 11E0:01E8) and `bs native` at the tick after it;
  2. DOS Birth's marks rebuilt here from its step log (sequence 2: `prepare` PRE; a `picture` k >= 2 and its fade
     O7:1A39 FADE_OUT(k); `show_picture` k FADE_IN(k); the first step after the fade O7:1A93 PIC(k); a `text`
     O7:196B followed by `text_line` j TEXT(j); `strip` O7:194A after TEXT(j) CLEAR(j); the fade R:01A8:0840
     POST_FADE; `setup` SETUP) equal every `bs f` line's mark at its DOS frame, and every line's f equals W
     (BRIEF-bs.md 3.6) computed here from the table, never decreasing;
  3. every mark is reached: 8 shows, 44 draws, 43 clears, the post fade and the hand-over each logged within
     0.1 s of its DOS instant; caption j is the replica's text exactly from line j's draw to its clear;
  4. P0: run.log's frame, snapshot and result lines and events.log equal bs_ref's; the DOS samples equal
     bs_ref's; the Windows samples equal bs_ref's before `bs show` and after `bs native`;
  5. the model goldens (label "Windows data + DOS listing (model)"): the view's frame hashes at t0 +
     pdos_frame_us(k) of Birth for k in BS_GOLD (`bswatch`) equal ext-timeline-golden.txt (`bsgolden` lines).
Checks on `bs_switch` (test 5): its Windows samples equal `bs`'s, its DOS samples bs_ref's, it switched, its core
outputs equal bs_ref's.
Checks on `bs_skip` (test 6): `bs hold` at the core's skip (SetGameCursor ra 11E0:094E), `bs end` at its Birth
end and `bs native` at the next tick; the replica's frame held from the hold to the hand-back (D8), after it the
Windows samples equal bs_skip_off's (the virtual screen); the core outputs equal bs_skip_off's.
--exe, --root and --port (private runs): the harness, the directory that receives the runs, outputs and
scripts (default build), the port whose build/gamedata, build/dosdata and build/cache are read.
Outputs build/harness/<variant>/timeline/<run>; prints one line per check and EXT_TIMELINE_OK or
EXT_TIMELINE_FAILED=n.  Only claude/port/build is written.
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
IN = BUILD                                 # build/gamedata, build/dosdata, build/cache are read here (--port)
OUT = BUILD                                # runs, outputs and scripts go here (--root)
EXE = None                                 # the harness (--exe; default build/x64/<variant>/civ_harness.exe)
DOSDATA = IN / "dosdata"
SCRIPTS = OUT / "timeline" / "scripts"
GOLDEN = HERE / "ext-timeline-golden.txt"
COMMON = ["--dos-data", str(DOSDATA), "--profile-samples", "100", "--presented", "1"]
GOLD_FRAMES = [54, 1952, 4040, 4120, 4620, 4766]
GAP_FRAMES = [1450, 1500, 1550, 1600]      # 20.69 .. 22.83 s after t0: inside the burn run's gap
WATCH = "--dos-watch"
BWATCH = "--dos-birth-watch"
# Birth's golden frames (D4b3): the first marker's bright draw, the first picture's fade from black and its
# end, inside the story, and after the T4 hand-over (frames of Birth's grid; the story ends near 10,400)
BIRTH_GOLD = [20, 69, 117, 1500, 4000, 7000, 10000, 12000]
# name: (script, virtual ms, options)
RUNS = {"start": ("start", 75000, ["--graphics", "dos", WATCH, ",".join(str(f) for f in GOLD_FRAMES + GAP_FRAMES)]),
        "switch": ("start", 75000, ["--switch-every", "997"]),
        "key": ("key", 20000, ["--graphics", "dos"]),
        "burn": ("burn", 30000, ["--graphics", "dos", WATCH, ",".join(str(f) for f in GAP_FRAMES)]),
        "birth": ("birth", 205000, ["--graphics", "dos", BWATCH, ",".join(str(f) for f in BIRTH_GOLD)]),
        "birth_switch": ("birth", 205000, ["--switch-every", "997"]),
        "birth_skip": ("birth_skip", 30000, ["--graphics", "dos"]),
        "hostkey": ("host:hostkey", 12000, ["--graphics", "dos", "--core-input-log", "1"]),
        "custom": ("host:custom", 20000, ["--graphics", "dos", "--core-input-log", "1"])}   # extension D5e
# extension BS3 (`--group bs`): the Birth synchronisation's runs, the Windows profile visible; its golden frames of
# Birth's grid: PRE (black), picture 1's fade-in start and middle, caption 1, inside the story, the post-Birth fade,
# after the hand-over (the held end)
BS_GOLD = [20, 69, 93, 200, 1500, 4000, 7000, 10000, 10480, 12000]
BS_RUNS = {"bs_ref": ("bs_birth", 205000, []),
           "bs": ("bs_birth", 205000, ["--birth-sync", "1", BWATCH, ",".join(str(f) for f in BS_GOLD)]),
           "bs_switch": ("bs_birth", 205000, ["--birth-sync", "1", "--switch-every", "997"]),
           "bs_skip": ("bs_skip", 40000, ["--birth-sync", "1"]),
           "bs_skip_off": ("bs_skip", 40000, [])}
# the host-input runs (D4c2; `host:` scripts): host-form lines for --host-input (draft A 12.4)
HOST_TEXT = {"hostkey": "# ext_timeline hostkey (C.15.3 row 5): a DOS key at 1 s, Down, Up and Return on the DOS box\n"
                        "at 1000 hkey down 58 2D ch 78\nat 1050 hkey up 58 2D\n"
                        "at 3300 hkey down 28 150\nat 3350 hkey up 28 150\n"
                        "at 3500 hkey down 26 148\nat 3550 hkey up 26 148\n"
                        "at 3700 hkey down 0D 1C ch 0D\nat 3750 hkey up 0D 1C\n",
             # extension D5e: Customize World from the DOS title box, then Return on its four questions
             "custom": "# ext_timeline custom (D5e): X at 1 s, the title box's hotkey c and Return, four Returns\n"
                       "at 1000 hkey down 58 2D ch 78\nat 1050 hkey up 58 2D\n"
                       "at 5000 hkey down 43 2E ch 63\nat 5050 hkey up 43 2E\n"
                       "at 5500 hkey down 0D 1C ch 0D\nat 5550 hkey up 0D 1C\n"
                       "at 8000 hkey down 0D 1C ch 0D\nat 8050 hkey up 0D 1C\n"
                       "at 9000 hkey down 0D 1C ch 0D\nat 9050 hkey up 0D 1C\n"
                       "at 10000 hkey down 0D 1C ch 0D\nat 10050 hkey up 0D 1C\n"
                       "at 11000 hkey down 0D 1C ch 0D\nat 11050 hkey up 0D 1C\n"}
SCRIPT_TEXT = {"start": "# ext_timeline start (S1): no input\n",
               "key": "# ext_timeline key: a base key line at 10 s (Space), keyboard to the focus window\n"
                      "hwnd 0\nat 10000 keydown 20 39 20\nat 10050 keyup 20 39\n",
               "burn": "# ext_timeline burn: S1 with a long CPU-bound gap (T6)\nat 20000 burn 3000\n",
               "birth": "# ext_timeline birth (p4-birth): Start a New Game (preselected: Enter), no key: the Birth\n"
                        "# movie plays to its end (about 198 s), then dialog 144\nhwnd 2004\nat 22000 char 0D\n",
               "birth_skip": "# ext_timeline birth_skip (new-game.script's start): Start a New Game, then the Birth\n"
                             "# skip key at 24 s (BeginWorldCreation returns at about 23.8 s)\nhwnd 2004\n"
                             "at 22000 char 0D\nhwnd 0\nat 24000 keydown 0D 1C 0D\nat 24050 keyup 0D 1C\n"}
# extension BS3: the `bs` group's scripts, under their own names (test.cmd's parallel runner may run both groups
# at once: neither rewrites a script the other's runs read)
BS_SCRIPT_TEXT = {"bs_birth": "# ext_timeline bs_birth (p4-birth): Start a New Game (preselected: Enter), no key: the\n"
                              "# Birth movie plays to its end, then dialog 144\nhwnd 2004\nat 22000 char 0D\n",
                  "bs_skip": "# ext_timeline bs_skip (BS3 test 6): Start a New Game, then a player's key at 30 s (the\n"
                             "# world is done at about 23.8 s)\nhwnd 2004\nat 22000 char 0D\nhwnd 0\n"
                             "at 30000 keydown 0D 1C 0D\nat 30050 keyup 0D 1C\n"}
# ---- extension D7j (BRIEF-d7.md unit D7j; the palace's reveal and the return's fade) ----------------------------------
PALACE_SAVE = "PALACE.SAV"                 # the edited copy of CAE3540B.SAV (aliveCivsMask 3), written beside the scripts
PALACE_MS = 41000
PALACE_VIEW_MS = 31000
PALACE_OPTS = ["--graphics", "dos", "--core-input-log", "1"]
RUNS["palace"] = ("host:palace", PALACE_MS, PALACE_OPTS)   # palace_prepare adds the seeded save
RUNS["palace_view"] = ("host:palace_view", PALACE_VIEW_MS, PALACE_OPTS)
PALACE_VIEW_PT = (80, 162)                 # the Status window's top (the DOS panel's sky and mini palace at 2x) inside
                                           # the core's palace rectangle (GetStatusPalaceRect 1218:0956)
HOST_TEXT["palace_view"] = ("# ext_timeline palace_view (D7j): X at 22 s, the title box's Load (l, Return), a click on the\n"
                            "# Status window's palace at 27 s (the palace view), Space at 29.5 s in its wait\n"
                            "at 22000 hkey down 58 2D ch 78\nat 22050 hkey up 58 2D\n"
                            "at 24500 hkey down 4C 26 ch 6C\nat 24550 hkey up 4C 26\n"
                            "at 25000 hkey down 0D 1C ch 0D\nat 25050 hkey up 0D 1C\n"
                            "at 27000 hmouse move %d %d\nat 27000 hmouse ldown %d %d\nat 27100 hmouse lup %d %d\n"
                            "at 29500 hkey down 20 39 ch 20\nat 29550 hkey up 20 39\n" % (PALACE_VIEW_PT * 3))
HOST_TEXT["palace"] = ("# ext_timeline palace (D7j): X at 22 s, the title box's Load (l, Return), turn 23's units, Return\n"
                       "# on the KING box, the keys 1 (section) and 1 (style), Space in the reveal and in the last wait\n"
                       "at 22000 hkey down 58 2D ch 78\nat 22050 hkey up 58 2D\n"
                       "at 24500 hkey down 4C 26 ch 6C\nat 24550 hkey up 4C 26\n"
                       "at 25000 hkey down 0D 1C ch 0D\nat 25050 hkey up 0D 1C\n" +
                       "".join("at %d hkey down 20 39 ch 20\nat %d hkey up 20 39\n" % (t, t + 50)
                               for t in (27500, 28500, 29500, 30500)) +
                       "at 32500 hkey down 0D 1C ch 0D\nat 32550 hkey up 0D 1C\n"
                       "at 34500 hkey down 31 02 ch 31\nat 34550 hkey up 31 02\n"
                       "at 36500 hkey down 31 02 ch 31\nat 36550 hkey up 31 02\n"
                       "at 37500 hkey down 20 39 ch 20\nat 37550 hkey up 20 39\n"
                       "at 39500 hkey down 20 39 ch 20\nat 39550 hkey up 20 39\n")
P_REVEAL = 146                             # G#10(1, 20): ceil(64,000 / floor(8,800 / 20)) frames (M10)
P_FADE = 30                                # R:0238:1B44 -> R:0000:04AA(5, ...): 5 steps x 6 frames (M5)
# ---- end of extension D7j ----
# ---- extension D7l (BRIEF-d7.md unit D7l; the spaceship screen's slots and its end) -----------------------------------
SPACE_SAVE = "SHIP.SAV"                    # the edited copy of CAE3540B.SAV (spaceshipFlags |= 200h), beside the scripts
SPACE_MS = 38000
RUNS["space"] = ("host:space", SPACE_MS, PALACE_OPTS)   # space_prepare adds the seeded save
HOST_TEXT["space"] = ("# ext_timeline space (D7l): X at 22 s, the title box's Load (l, Return), World > Spaceships\n"
                      "# (Alt+W, s) at 28 s, Return on 'Which nation?' at 31 s, Space at 34 s on the spaceship screen\n"
                      "at 22000 hkey down 58 2D ch 78\nat 22050 hkey up 58 2D\n"
                      "at 24500 hkey down 4C 26 ch 6C\nat 24550 hkey up 4C 26\n"
                      "at 25000 hkey down 0D 1C ch 0D\nat 25050 hkey up 0D 1C\n"
                      "at 28000 hkey down 12 38 alt\nat 28050 hkey down 57 11 alt ch 77\nat 28100 hkey up 57 11\n"
                      "at 28150 hkey up 12 38\n"
                      "at 28500 hkey down 53 1F ch 73\nat 28550 hkey up 53 1F\n"
                      # extension D6fS-b: Return chooses the DOS WORLD box's SpaceShips row (s only highlights it)
                      "at 29000 hkey down 0D 1C ch 0D\nat 29050 hkey up 0D 1C\n"
                      "at 31000 hkey down 0D 1C ch 0D\nat 31050 hkey up 0D 1C\n"
                      "at 34000 hkey down 20 39 ch 20\nat 34050 hkey up 20 39\n")
SPACE_SLOTS = [30, 11, 20, 8, 150]         # O18:00D0..0140: slots 1..5's rates
# ---- end of extension D7l ----
# ---- extension D7n (BRIEF-d7.md unit D7n; the conquered leaders' fades and dissolve) --------------------------------
CONQ_SAVE = "CONQUEST.SAV"                 # the edited copy of CAE3540B.SAV (ext_adapt.py's D7N_CONQ_EDITS)
CONQ_EDITS = [("aliveCivsMask", 3), ("byte[0x8B75]", 1), ("byte[0x8B8A]", 3), ("byte[0x8B8B]", 1)]
CONQ_MS = 61500
CONQ_OPTS = ["--graphics", "windows", "--core-input-log", "1"]
RUNS["conquest"] = ("host:conquest", CONQ_MS, CONQ_OPTS)   # conquest_prepare adds the seeded save
CONQ_CHORD = 39500
HOST_TEXT["conquest"] = ("# ext_timeline conquest (D7n): the Windows title's L and Return, turn 23's units, palace\n"
                         "# by keys, the profile chord at 39.5 s, Space at 41.5 s (the conqueror ending) and at 60 s\n"
                         "at 24500 hkey down 4C 26 ch 4C\nat 24500 hkey up 4C 26\n"
                         "at 25000 hkey down 0D 1C ch 0D\nat 25050 hkey up 0D 1C\n" +
                         "".join("at %d hkey down 20 39 ch 20\nat %d hkey up 20 39\n" % (u, u + 50)
                                 for u in (27500, 28500, 29500, 30500)) +
                         "at 32500 hkey down 0D 1C ch 0D\nat 32550 hkey up 0D 1C\n"
                         "at 34500 hkey down 31 02 ch 31\nat 34550 hkey up 31 02\n"
                         "at 36500 hkey down 31 02 ch 31\nat 36550 hkey up 31 02\n"
                         "at 38500 hkey down 20 39 ch 20\nat 38550 hkey up 20 39\n"
                         "at 39500 hkey down 11 1D ctrl\nat 39510 hkey down 10 2A ctrl shift\n"
                         "at 39520 hkey down 08 0E ctrl shift ch 7F\nat 39530 hkey down 08 0E ctrl shift repeat ch 7F\n"
                         "at 39540 hkey up 08 0E\nat 39550 hkey up 10 2A\nat 39560 hkey up 11 1D\n"
                         "at 41500 hkey down 20 39 ch 20\nat 41550 hkey up 20 39\n"
                         "at 60000 hkey down 20 39 ch 20\nat 60050 hkey up 20 39\n")
CONQ_PORTRAITS = [13, 11]                  # LEADER_PORTRAIT of the victims' tribes
CONQ_PLACES = [0, 6]                       # O9:1254..1299
CONQ_OUT = 30                              # O9:1079: R:0000:04AA(5): 5 steps x 6 frames (M5)
CONQ_IN = 48                               # O9:124C: 8 steps x 6 frames (M5)
CONQ_DISSOLVE = 219                        # G#10(1, 1Eh): ceil(64,000 / floor(8,800 / 30)) frames (M10)
# ---- extension D7i (BRIEF-d7.md unit D7i; the discovery's fade-in) -----------------------------------------------------
DISC_SAVE = "DISCOVER.SAV"                 # the edited copy of CAE3540B.SAV (ext_adapt.py's d7i-disc edits)
DISC_EDITS = [("aliveCivsMask", 187), ("difficultyLevel", 0), ("civResearchProgress[1]", 0x4000)]
DISC_MS = 37000
RUNS["discovery"] = ("host:discovery", DISC_MS, PALACE_OPTS)   # discovery_prepare adds the seeded save
HOST_TEXT["discovery"] = ("# ext_timeline discovery (D7i): X at 22 s, the title box's Load (l, Return), turn 23's units,\n"
                          "# Space at 36 s on the discovery (turn 24's research: dialog 146)\n"
                          "at 22000 hkey down 58 2D ch 78\nat 22050 hkey up 58 2D\n"
                          "at 24500 hkey down 4C 26 ch 6C\nat 24550 hkey up 4C 26\n"
                          "at 25000 hkey down 0D 1C ch 0D\nat 25050 hkey up 0D 1C\n" +
                          "".join("at %d hkey down 20 39 ch 20\nat %d hkey up 20 39\n" % (t, t + 50)
                                  for t in (28000, 29000, 30000, 31000)) +
                          "at 36000 hkey down 20 39 ch 20\nat 36050 hkey up 20 39\n")
DISC_STEPS = 30                            # R:0ADE:198C: R:0000:04AA(1Eh, DGROUP:C5BE)
DISC_FRAMES = 180                          # 30 steps x 6 frames (M5); in play the session's first fade is long past
# ---- end of extension D7i ----
# ---- end of extension D7n ----
B_POST = 30                                # R:01A8:0840: 5 fade steps x 6 frames (M5)
B_END_WAIT = 180                           # O7:1B70
BURN_US = 3000000
DISSOLVE_FRAMES = 146                      # M10: ceil(64,000 / floor(8,800 / 20))

# M1 (pdos_clock.h): a VGA frame is 17,024 PIT clocks of 1,193,182 Hz
PIT_HZ = 1193182
FRAME_CLK = 17024
# C.6.3 (no key; frames from t0)
LINES = [54, 422, 727, 1034, 1157, 1279, 1402, 1524, 1647, 1769, 1892,
         2014, 2137, 2344, 2467, 2749, 2872, 2994, 3117, 3239, 3362, 3484, 3607, 3729]
CLEARS = [299, 972, 2259, 2663, 3852]
SINGLE = [("loop_a_end", 1952), ("loop_b_end", 3912), ("dissolve", 4620), ("show", 4766), ("title", 4766),
          ("end", 4766)]
STRIPS = [(0, 4040), (79, 4119)]
HANDOVER = 4766

failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


def frame_us(k):
    return (k * FRAME_CLK * 1000000 + PIT_HZ - 1) // PIT_HZ


def tick_frame(n):
    """M7: the frame (from the tune start) at which tick n arrives"""
    return 0 if n == 0 else n + (n - 1) // 6


def outdir(variant, name):
    return OUT / "harness" / variant / "timeline" / name


def execute(variant, name):
    r = "tl-" + name
    out = outdir(variant, name)
    for d in (OUT / "run" / r, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    (OUT / "run").mkdir(parents=True, exist_ok=True)
    script_name, ms, opts = RUNS[name] if name in RUNS else BS_RUNS[name]
    if script_name.startswith("host:"):
        source = ["--host-input", str(SCRIPTS / (script_name[5:] + ".hostinput"))]
    else:
        source = ["--script", str(SCRIPTS / (script_name + ".script"))]
    exe = EXE if EXE is not None else hostbin.program(BUILD, variant, "civ_harness")
    args = [str(exe), "--gamedata", str(IN / "gamedata"),
            "--run", str(OUT / "run" / r), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(ms)] + source + [
            "--oob-allowlist", str(IN / "cache" / "oob-allowlist.txt")] + COMMON + opts
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    return name, p.returncode


def lines(path, prefix=None):
    if not path.is_file():
        return None
    ls = path.read_text(encoding="utf-8", errors="replace").splitlines()
    return [l for l in ls if prefix is None or l.startswith(prefix)]


def parse_steps(ls):
    """`step <seq> <op> frame F us U dos ADDR arg A` -> dicts"""
    out = []
    for l in ls:
        p = l.split()
        if len(p) >= 11 and p[0] == "step" and p[3] == "frame" and p[5] == "us" and p[7] == "dos":
            out.append({"seq": int(p[1]), "op": p[2], "frame": int(p[4]), "us": int(p[6]), "dos": p[8],
                        "arg": int(p[10])})
    return out


def watches(ls, kind="watch"):
    """`watch frame F us U sha256 SHA` (or `bwatch`, Birth's) -> {F: (U, SHA)}"""
    out = {}
    for l in ls or []:
        p = l.split()
        if len(p) == 7 and p[0] == kind and p[1] == "frame" and p[3] == "us" and p[5] == "sha256":
            out[int(p[2])] = (int(p[4]), p[6])
    return out


# the goldens of this run by kind (`golden`: the intro's, `bgolden`: Birth's), written by --record
GOT = {}


def goldens(kind):
    """ext-timeline-golden.txt `<kind> frame F sha256 SHA` -> {F: SHA}"""
    gold = {}
    for l in lines(GOLDEN) or []:
        p = l.split()
        if len(p) == 5 and p[0] == kind and p[1] == "frame" and p[3] == "sha256":
            gold[int(p[2])] = p[4]
    return gold


def record_goldens():
    old = {k: goldens(k) for k in ("golden", "bgolden", "bsgolden")}
    for k in old:
        if k in GOT:
            old[k] = GOT[k]
    GOLDEN.write_text("# ext_timeline.py model goldens (ext-d1-draft-C.md C-9, C.15.3 `start` and `birth`): the DOS\n"
                      "# profile's presented N frame hash at t0 + pdos_frame_us(k) of the DOS intro (`golden`) and of\n"
                      "# DOS Birth (`bgolden`), harness frame_sha form.  Label: DOS listing (model).  Recorded by\n"
                      "# extensions D4b2b2 (the intro) and D4b3 (Birth); hashes only.  Extension BS3 (`bsgolden`): the\n"
                      "# Windows profile's view of the Birth synchronisation at t0 + pdos_frame_us(k) of DOS Birth, label\n"
                      "# Windows data + DOS listing (model).\n" +
                      "".join("golden frame %d sha256 %s\n" % (f, old["golden"][f]) for f in GOLD_FRAMES
                              if f in old["golden"]) +
                      "".join("bgolden frame %d sha256 %s\n" % (f, old["bgolden"][f]) for f in BIRTH_GOLD
                              if f in old["bgolden"]) +
                      "".join("bsgolden frame %d sha256 %s\n" % (f, old["bsgolden"][f]) for f in BS_GOLD
                              if f in old["bsgolden"]),
                      encoding="utf-8")


def samples(path):
    """profiles.log `sample k virtual_us U windows SHA dos SHA` -> [(k, us, {profile: sha})]"""
    out = []
    for l in lines(path, "sample ") or []:
        p = l.split()
        shas = {p[i]: p[i + 1] for i in range(4, len(p) - 1, 2)}
        out.append((int(p[1]), int(p[3]), shas))
    return out


def check_start(variant):
    out = outdir(variant, "start")
    tl = lines(out / "timeline.log")
    if not check(tl is not None, "start: timeline.log written (the DOS profile registered)"):
        return
    steps = [s for s in parse_steps(tl) if s["seq"] == 1]
    starts = [s for s in steps if s["op"] == "start"]
    probes = [l.split() for l in tl if l.startswith("probe CreateSequencePlayer enter ra 11E0:00A5 ")]
    t0 = starts[0]["us"] if len(starts) == 1 else None
    check(len(starts) == 1 and len(probes) == 1 and t0 == int(probes[0][-1]),
          "start: 1. one intro start, t0 = %s us = the probe time of CreateSequencePlayer ra 11E0:00A5 (%s)"
          % (t0, probes[0][-1] if probes else "none"))
    if t0 is None:
        return
    bad = []

    def want(op, frame, arg=None, nth=0):
        hits = [s for s in steps if s["op"] == op and (arg is None or s["arg"] == arg)]
        if len(hits) <= nth:
            bad.append("%s%s missing" % (op, "" if arg is None else "(%d)" % arg))
            return
        s = hits[nth]
        if s["frame"] != frame or s["us"] != t0 + frame_us(frame):
            bad.append("%s%s frame %d us %d (want frame %d us %d)" % (
                op, "" if arg is None else "(%d)" % arg, s["frame"], s["us"], frame, t0 + frame_us(frame)))

    for i, f in enumerate(LINES):
        want("line", f, i + 1)
    got_lines = [s["frame"] for s in steps if s["op"] == "line" and 1 <= s["arg"] <= 24]
    if len(got_lines) != 24:
        bad.append("%d credit lines (want 24)" % len(got_lines))
    got_clears = [s["frame"] for s in steps if s["op"] == "clear"]
    if got_clears != CLEARS:
        bad.append("clears on %s (want %s)" % (got_clears, CLEARS))
    for f in CLEARS:
        want("clear", f, None, CLEARS.index(f))
    for op, f in SINGLE:
        want(op, f)
        if len([s for s in steps if s["op"] == op]) != 1:
            bad.append("%s %d times" % (op, len([s for s in steps if s["op"] == op])))
    for a, f in STRIPS:
        want("strip", f, a)
    nstrip = len([s for s in steps if s["op"] == "strip"])
    if nstrip != 80:
        bad.append("%d strips (want 80)" % nstrip)
    if any(s["op"] in ("getkey", "abandon", "finish", "tail") for s in steps):
        bad.append("a key read, an abandon or a finish in a run without input")
    check(not bad, "start: 2. the intro's steps on the frames of C.6.3 (lines 1..24 on %d..%d, clears %s, loop A "
          "1952, loop B 3912, strips 4040..4119, dissolve 4620, hand-over 4766 = %.6f s after t0)%s"
          % (LINES[0], LINES[-1], CLEARS, frame_us(HANDOVER) / 1e6, "" if not bad else ": " + "; ".join(bad[:6])))
    sm = samples(out / "profiles.log")
    t_end = t0 + frame_us(HANDOVER)
    during = [s for s in sm if t0 < s[1] < t_end]
    after = [s for s in sm if s[1] > t_end]
    differs = len([s for s in during if s[2].get("dos") != s[2].get("windows")])
    held = len(set(s[2].get("dos") for s in after))
    pres = lines(out / "presented.log", "presented ") or []
    n_shows = 0
    n_small = 0
    for l in pres:
        p = l.split()
        if len(p) >= 11 and p[2] == "tick" and int(p[4]) > t0:
            n_shows += 1
            n_small += p[8] == "320" and p[10] == "200"
    w = watches(tl)
    box_sha = w.get(HANDOVER, (0, None))[1]
    check(len(during) > 0 and differs == len(during) and len(after) > 0 and held == 1 and n_shows > 0 and
          n_small == n_shows and after[0][2].get("dos") == box_sha,
          "start: 3. the DOS view shows the intro (%d of %d samples before the hand-over differ from the Windows "
          "frame; %d of %d tick shows after t0 are the 320x200 N frame) and holds one frame after it, the title box "
          "of the watched frame %d (%d samples, %d distinct)" % (differs, len(during), n_small, n_shows, HANDOVER,
                                                              len(after), held))
    boxes = [s for s in steps if s["op"] == "title_box"]
    mz = [l.split() for l in tl if l.startswith("probe MenuZ enter ra 11E0:0729 ")]
    check(len(boxes) == 1 and boxes[0]["frame"] == HANDOVER and boxes[0]["us"] == t_end and boxes[0]["arg"] == 0 and
          len(mz) >= 1 and int(mz[0][-1]) < t_end and not [s for s in steps if s["op"] in ("title_row", "title_chosen")],
          "start: 4. the title box at the hand-over (frame %d, %.6f s after t0), row 0; the core at its title MenuZ "
          "from %s us" % (HANDOVER, frame_us(HANDOVER) / 1e6, mz[0][-1] if mz else "never"))
    got = {f: w[f][1] for f in GOLD_FRAMES if f in w and w[f][0] == t0 + frame_us(f)}
    GOT["golden"] = got
    gold = dict(got) if RECORD else goldens("golden")
    bad = [f for f in GOLD_FRAMES if gold.get(f) is None or got.get(f) != gold.get(f)]
    check(len(gold) == len(GOLD_FRAMES) and not bad,
          "start: 5. the model goldens (DOS listing (model)): the DOS frame hashes at t0 + pdos_frame_us(k), k = %s, "
          "equal ext-timeline-golden.txt%s" % (", ".join(str(f) for f in GOLD_FRAMES),
                                               "" if not bad else ": differ at %s" % bad))


def check_key(variant):
    out = outdir(variant, "key")
    tl = lines(out / "timeline.log")
    if not check(tl is not None, "key: timeline.log written"):
        return
    steps = [s for s in parse_steps(tl) if s["seq"] == 1]
    starts = [s for s in steps if s["op"] == "start"]
    skips = [l.split() for l in tl if l.startswith("probe SetGameCursor enter ra 11E0:08D7 ")]
    if not check(len(starts) == 1 and len(skips) >= 1, "key: one intro start (t0 %s us) and the core's skip probe "
                 "(SetGameCursor ra 11E0:08D7) at %s us" % (starts[0]["us"] if starts else "-",
                                                             skips[0][-1] if skips else "never")):
        return
    t0 = starts[0]["us"]
    tk = int(skips[0][-1])
    # loop A's key tests: after the wait of column x (x = 2..319) at tick floor(21 (x - 1) / 4); the first at
    # an instant after the key's (a key at a test's own microsecond is seen by the next test)
    want_a = None
    for x in range(2, 320):
        f = tick_frame((21 * (x - 1)) // 4)
        if t0 + frame_us(f) > tk:
            want_a = f
            break
    a_end = [s for s in steps if s["op"] == "loop_a_end"]
    dis = [s for s in steps if s["op"] == "dissolve"]
    box = [s for s in steps if s["op"] == "title_box"]
    want_box = want_a + DISSOLVE_FRAMES if want_a is not None else None
    check(want_a is not None and len(a_end) == 1 and a_end[0]["frame"] == want_a and
          a_end[0]["us"] == t0 + frame_us(want_a) and len(dis) == 1 and dis[0]["frame"] == want_a,
          "key: the DOS reaction starts at the core's skip probe time (source 1): loop A ends at its first key test "
          "after it, frame %s (%s), and the dissolve starts there" % (want_a, a_end[0]["frame"] if a_end else "none"))
    check(len(box) == 1 and box[0]["frame"] == want_box and box[0]["us"] == t0 + frame_us(want_box) and
          box[0]["arg"] == 0,
          "key: the title box at the computed frame %s (%.6f s after t0; got %s), row 0" % (
              want_box, frame_us(want_box) / 1e6 if want_box else 0, box[0]["frame"] if box else "none"))
    sm = samples(out / "profiles.log")
    after = [s[2].get("dos") for s in sm if want_box is not None and s[1] > t0 + frame_us(want_box)]
    mz = [l.split() for l in tl if l.startswith("probe MenuZ enter ra 11E0:0729 ")]
    check(len(after) > 0 and len(set(after)) == 1,
          "key: the box is held afterwards (%d samples, %d distinct; the core's title MenuZ at %s us)" % (
              len(after), len(set(after)), mz[0][-1] if mz else "never"))


def check_burn(variant):
    out = outdir(variant, "burn")
    run = lines(out / "run.log") or []
    tl = lines(out / "timeline.log")
    bl = [l.split() for l in run if l.startswith("burn virtual_us ")]
    if not check(len(bl) == 1 and int(bl[0][4]) - int(bl[0][2]) == BURN_US and tl is not None,
                 "burn: the gap is logged once (%s)" % (" ".join(bl[0]) if bl else "none")):
        return
    a, b = int(bl[0][2]), int(bl[0][4])
    sm = samples(out / "profiles.log")
    inside = [s for s in sm if a < s[1] < b]
    pres = lines(out / "presented.log", "presented ") or []
    shows = [l for l in pres if len(l.split()) >= 5 and l.split()[2] == "tick" and a < int(l.split()[4]) < b]
    before = [s[2].get("dos") for s in sm if s[1] <= a]
    after = [s[2].get("dos") for s in sm if s[1] >= b]
    check(not inside and not shows and before and after and before[-1] != after[0],
          "burn: no DOS sample and no show inside the gap %d..%d us; the first sample after it differs from the last "
          "before it (%d inside, %d shows)" % (a, b, len(inside), len(shows)))
    ws = watches(lines(outdir(variant, "start") / "timeline.log"))
    wb = watches(tl)
    inside_w = [f for f in GAP_FRAMES if f in wb and a < wb[f][0] < b]
    check(len(inside_w) == len(GAP_FRAMES) and all(wb[f] == ws.get(f) for f in GAP_FRAMES),
          "burn: the watched frames %s lie inside the gap and hash as in `start` (the timeline catches up exactly)"
          % GAP_FRAMES)
    sb = [s for s in parse_steps(tl) if s["seq"] == 1]
    ss = [s for s in parse_steps(lines(outdir(variant, "start") / "timeline.log")) if s["seq"] == 1]
    end = sb[-1]["us"] if sb else 0
    check(sb and sb == [s for s in ss if s["us"] <= end],
          "burn: the intro's %d steps up to %d us equal `start`'s" % (len(sb), end))


def core_outputs(out):
    run = lines(out / "run.log")
    ev = lines(out / "events.log")
    if run is None or ev is None:
        return None
    return [l for l in run if l.startswith(("frame ", "snapshot ", "result "))], ev


def check_switch(variant):
    a = samples(outdir(variant, "start") / "profiles.log")
    b = samples(outdir(variant, "switch") / "profiles.log")
    # the watch evaluates the DOS view between ticks only through the timelines (partition-independent):
    # the samples are compared as before
    da = [(k, us, s.get("dos")) for k, us, s in a]
    db = [(k, us, s.get("dos")) for k, us, s in b]
    first = next((i for i in range(min(len(da), len(db))) if da[i] != db[i]), None)
    check(len(da) > 0 and da == db, "switch: the %d DOS samples equal the DOS-all-along run's (T2)%s" % (
        len(db), "" if first is None else ": first difference at sample %d" % (first + 1)))
    end = lines(outdir(variant, "switch") / "profiles.log", "end ") or [""]
    p = end[0].split()
    switches = int(p[p.index("switches") + 1]) if "switches" in p else 0
    refused = int(p[p.index("refused") + 1]) if "refused" in p else -1
    check(switches >= 1 and refused == 0, "switch: %d switches, %d refused" % (switches, refused))
    ca = core_outputs(outdir(variant, "start"))
    cb = core_outputs(outdir(variant, "switch"))
    check(ca is not None and ca == cb, "P0: run.log's frame, snapshot and result lines and events.log of both runs "
          "are equal (%s core lines)" % (len(ca[0]) if ca else "no"))


def probe_us(tl, prefix):
    """the probe times of `probe <prefix> ... us U` lines"""
    return [int(l.split()[-1]) for l in tl if l.startswith("probe " + prefix + " ")]


def tick_shows(out, kinds=("tick",)):
    """presented.log `presented k tick|view virtual_us U profile dos w W h H ...` -> [(U, W, H)]; a change of
    the frame kind between ticks is presented as a `view` show"""
    shows = []
    for l in lines(out / "presented.log", "presented ") or []:
        p = l.split()
        if len(p) >= 11 and p[2] in kinds:
            shows.append((int(p[4]), int(p[8]), int(p[10])))
    return shows


def birth_event_check(steps):
    """C.8.2, C.8.3, M7, M12 from Birth's steps alone: [(event frame, kind, lines, dim, end frame, due)], the
    tune frame, and the problems found"""
    evs = []
    tune = None
    cur = None
    fades = 0
    bad = []
    for s in steps:
        op = s["op"]
        if op == "event":
            cur = {"f": s["frame"], "lines": s["arg"], "dim": False, "kind": None, "end": None, "due": None,
                   "first_fade": False}
            evs.append(cur)
        elif op == "tune" and s["arg"] == 4 and tune is None:
            tune = s["frame"]
        elif op == "fade":
            if cur is not None and cur["end"] is None and fades == 0:
                cur["first_fade"] = True
            fades += 1
        elif cur is not None and cur["end"] is None:
            if op == "dim":
                cur["dim"] = True
            elif op == "line" and s["arg"] == 0:
                cur["kind"] = "eof"
            elif op == "text_line":
                cur["kind"] = "text"
            elif op == "picture":
                cur["kind"] = "picture"
            elif op == "due":
                cur["end"] = s["frame"]
                cur["due"] = s["arg"]
            elif op == "story_end":
                cur["end"] = s["frame"]
    for i, e in enumerate(evs):
        if e["kind"] == "eof" or e["end"] is None:
            continue
        want = (20 if e["dim"] else 15) + (96 + (1 if e["first_fade"] else 0) if e["kind"] == "picture" else 0)
        if e["dim"] != (e["lines"] < 40) or e["end"] - e["f"] != want:
            bad.append("event %d at %d (%s, lines %d, dim %s) takes %d frames (want %d)" % (
                i, e["f"], e["kind"], e["lines"], e["dim"], e["end"] - e["f"], want))
        if i + 1 < len(evs):
            after = e["lines"] + (1 if e["kind"] == "text" else 0)
            if after == 0:
                nf = e["end"] if e["due"] <= 0 else None
            else:
                nf = e["end"] if e["due"] <= 0 else max(e["end"], tune + tick_frame(e["due"]))
            if evs[i + 1]["f"] != nf:
                bad.append("event %d at %d (want %s: due %d, tune %s)" % (i + 1, evs[i + 1]["f"], nf, e["due"], tune))
    return evs, tune, bad


def check_birth(variant):
    out = outdir(variant, "birth")
    tl = lines(out / "timeline.log")
    if not check(tl is not None, "birth: timeline.log written"):
        return
    all_steps = parse_steps(tl)
    steps = [s for s in all_steps if s["seq"] == 2]
    starts = [s for s in steps if s["op"] == "start"]
    seek = probe_us(tl, "SeekSequence enter ra 11E0:01AA")
    intro_end = [s for s in all_steps if s["seq"] == 1 and s["op"] in ("finish", "abandon")]
    t0 = starts[0]["us"] if len(starts) == 1 else None
    if not check(len(starts) == 1 and len(seek) == 1 and t0 == seek[0] and intro_end and intro_end[0]["us"] <= t0,
                 "birth: 1. one Birth start, t0 = %s us = the probe time of SeekSequence ra 11E0:01AA (%s); the intro "
                 "ended there (C.6.6)" % (t0, seek[0] if seek else "none")):
        return
    evs, tune, bad = birth_event_check(steps)
    ntext = len([e for e in evs if e["kind"] == "text"])
    npic = len([e for e in evs if e["kind"] == "picture"])
    check(not bad and evs and evs[-1]["kind"] == "eof" and ntext > 0 and npic > 0 and tune is not None,
          "birth: 2. the event frames against the schedule: %d events (%d text lines, %d pictures, the end of the "
          "file), each from its waits and each next at its due tick (tune at frame %s)%s" % (
              len(evs), ntext, npic, tune, "" if not bad else ": " + "; ".join(bad[:4])))
    op1 = {}
    for s in steps:
        op1.setdefault(s["op"], s)
    f_end = op1["story_end"]["frame"] if "story_end" in op1 else None
    f_setup = op1["setup"]["frame"] if "setup" in op1 else None
    bend = probe_us(tl, "DestroySequencePlayer enter ra 11E0:01E8")
    setup = probe_us(tl, "RunNewGameSetup enter ra 11E0:020A")
    post3 = [s for s in all_steps if s["seq"] == 3]
    eof = evs[-1] if evs else None
    ok3 = (f_end is not None and eof is not None and eof["kind"] == "eof" and
           f_end == eof["f"] + (5 if eof["dim"] else 0) + B_END_WAIT and
           op1.get("birth_end", {}).get("frame") == f_end and f_setup == f_end + B_POST and
           len(bend) >= 1 and t0 + frame_us(f_setup) < bend[0] and not post3 and "skip" not in op1)
    shows = tick_shows(out)
    first = evs[0]["f"] if evs else 0
    during = [s for s in shows if t0 + frame_us(first) < s[0] < (setup[0] if setup else 0)]
    after = [s for s in tick_shows(out, ("tick", "view")) if setup and s[0] > setup[0]]
    n_n = len([s for s in during if s[1] == 320 and s[2] == 200])
    sp = op1.get("setup_page")                     # extension D5c: SETUP_PAGE(0, row 0) at the hand-over
    ok3 = ok3 and sp is not None and sp["frame"] == f_setup and sp["arg"] == 0
    handed = [s for s in during if f_setup is not None and s[0] >= t0 + frame_us(f_setup)]
    n_after = len([s for s in after if s[1:] == (320, 200)])
    check(ok3 and during and n_n == len(during) and handed and n_after == len(after),
          "birth: 3. T4 (C.8.7): wait(180) after the end of the file, the story's end at frame %s (%.3f s), the "
          "post-Birth fade and R:01A8:087C at frame %s with the DOS setup page (D5c), before the core's Birth end "
          "(%s us; no post-Birth timeline); %d of %d shows during Birth are the N frame, %d of them from the "
          "hand-over (the setup page); %d of %d after the core's setup are the N frame (D5c)" % (
              f_end, frame_us(f_end) / 1e6 if f_end else 0, f_setup, bend[0] if bend else "never", n_n, len(during),
              len(handed), n_after, len(after)))
    w = watches(tl, "bwatch")
    got = {f: w[f][1] for f in BIRTH_GOLD if f in w and w[f][0] == t0 + frame_us(f)}
    GOT["bgolden"] = got
    gold = dict(got) if RECORD else goldens("bgolden")
    bad = [f for f in BIRTH_GOLD if gold.get(f) is None or got.get(f) != gold.get(f)]
    check(len(gold) == len(BIRTH_GOLD) and not bad,
          "birth: 4. the Birth model goldens (DOS listing (model)): the DOS frame hashes at t0 + pdos_frame_us(k), "
          "k = %s, equal ext-timeline-golden.txt%s" % (", ".join(str(f) for f in BIRTH_GOLD),
                                                       "" if not bad else ": differ at %s" % bad))


def check_birth_switch(variant):
    a = samples(outdir(variant, "birth") / "profiles.log")
    b = samples(outdir(variant, "birth_switch") / "profiles.log")
    da = [(k, us, s.get("dos")) for k, us, s in a]
    db = [(k, us, s.get("dos")) for k, us, s in b]
    first = next((i for i in range(min(len(da), len(db))) if da[i] != db[i]), None)
    check(len(da) > 0 and da == db, "birth_switch: the %d DOS samples equal the `birth` run's (T2)%s" % (
        len(db), "" if first is None else ": first difference at sample %d" % (first + 1)))
    ca = core_outputs(outdir(variant, "birth"))
    cb = core_outputs(outdir(variant, "birth_switch"))
    check(ca is not None and ca == cb, "birth_switch: P0: the core outputs of both runs are equal (%s core lines)" % (
        len(ca[0]) if ca else "no"))


def check_birth_skip(variant):
    out = outdir(variant, "birth_skip")
    tl = lines(out / "timeline.log")
    if not check(tl is not None, "birth_skip: timeline.log written"):
        return
    all_steps = parse_steps(tl)
    b = [s for s in all_steps if s["seq"] == 2]
    p3 = [s for s in all_steps if s["seq"] == 3]
    skip = probe_us(tl, "SetGameCursor enter ra 11E0:094E")
    bend = probe_us(tl, "DestroySequencePlayer enter ra 11E0:01E8")
    setup = probe_us(tl, "RunNewGameSetup enter ra 11E0:020A")
    if not check(len(skip) >= 1 and len(bend) == 1 and len(setup) == 1 and skip[0] <= bend[0] <= setup[0] and
                 not [s for s in b if s["op"] == "story_end" and s["us"] < skip[0]],
                 "birth_skip: the core's Birth skip at %s us, its Birth end at %s us and its setup at %s us, during the "
                 "DOS story" % (skip[0] if skip else "-", bend[0] if bend else "-", setup[0] if setup else "-")):
        return
    td = bend[0]
    dos_skip = [s for s in b if s["op"] == "skip"]
    ab = [s for s in b if s["op"] == "abandon"]
    st3 = [s for s in p3 if s["op"] == "start"]
    fades_before = [s for s in all_steps if s["op"] == "fade" and s["us"] <= td]
    want_post = B_POST + (0 if fades_before else 1)
    if dos_skip and dos_skip[0]["us"] <= td:
        # the DOS skip at its next due event came first: the post-Birth steps run on Birth's own timeline
        su = [s for s in b if s["op"] == "setup"]
        ok = not st3 and su and su[0]["frame"] == dos_skip[0]["frame"] + want_post
        post_end = su[0]["us"] if su else None
        how = "the DOS skip came first (frame %d)" % dos_skip[0]["frame"]
    else:
        su = [s for s in p3 if s["op"] == "setup"]
        ok = (len(ab) == 1 and ab[0]["us"] == td and len(st3) == 1 and st3[0]["us"] == td and su and
              su[0]["frame"] == want_post)
        post_end = su[0]["us"] if su else None
        how = "Birth abandoned at %d us, the post-Birth timeline from there" % td
    shows = tick_shows(out)
    during = [s for s in shows if post_end is not None and td < s[0] < post_end]
    later = [s for s in tick_shows(out, ("tick", "view")) if post_end is not None and s[0] > max(post_end, setup[0])]
    sp = [s for s in all_steps if s["op"] == "setup_page"]     # extension D5c: the DOS setup page at the hand-over
    ok = ok and len(sp) >= 1 and sp[0]["us"] == post_end and sp[0]["arg"] == 0
    check(ok and during and all(s[1:] == (320, 200) for s in during) and later and later[0][1:] == (320, 200),
          "birth_skip: C.8.8: %s; the hand-over R:01A8:087C %d frames later (%s us) with the DOS setup page (D5c); "
          "the %d shows during the fade are the N frame, the first after it with the core at its setup is %s (D5c: "
          "the setup page's N frame)" % (
              how, want_post, post_end, len(during), "x".join(str(v) for v in later[0][1:]) if later else "none"))


# ---- extension BS3: the Birth synchronisation (BRIEF-bs.md 5.2 tests 4..6) ------------------------------------
TICK_US = 16667                            # PRESENT_TICK_PERIOD_US (profile.h)


def bs_lines(tl):
    """timeline.log's `bs ...` lines -> (start dict or None, [f dicts], {kind: us})"""
    start = None
    fl = []
    ev = {}
    for l in tl:
        p = l.split()
        if len(p) < 3 or p[0] != "bs":
            continue
        if p[1] == "start" and start is None:
            d = {"us": int(p[3]), "frame": int(p[5]), "end": int(p[9])}
            for key in ("sw", "fo", "ts", "te"):
                d[key] = [0] + [int(v) for v in p[p.index(key) + 1].split(",")]
            start = d
        elif p[1] == "f" and len(p) == 20:
            fl.append({"us": int(p[3]), "dos": int(p[5]), "phase": p[7], "k": int(p[9]), "n": int(p[11]),
                       "len": int(p[13]), "f": int(p[15]), "pic": int(p[17]), "text": int(p[19])})
        elif p[1] in ("show", "hold", "end", "native") and p[2] == "virtual_us":
            ev.setdefault(p[1], int(p[3]))
        elif p[1] in ("off", "failed"):
            ev.setdefault(p[1], l)
    return start, fl, ev


def dos_marks(steps):
    """DOS Birth's sync marks (pdos_birth.c, extension BS3) rebuilt from its step log (sequence 2):
    [(frame, phase, k, len, us)], in order; several at one frame: the last one rules.  A fade's length is the
    wait the program set: the frames to its next step."""
    marks = []
    cur = None

    def next_frame(i):
        later = [x for x in steps[i + 1:] if x["frame"] > steps[i]["frame"]]
        return later[0] if later else None

    picno = 0
    for i, st in enumerate(steps):
        op, dos, fr, us = st["op"], st["dos"], st["frame"], st["us"]
        if op == "prepare":                                    # PRE
            cur = ("pre", 0)
            marks.append((fr, "pre", 0, 0, us))
        elif op == "picture":
            picno = st["arg"]
        elif op == "fade" and dos == "O7:1A39" and picno >= 2:    # FADE_OUT(n), picture 1's: PRE stays
            nx = next_frame(i)
            cur = ("fade_out", picno)
            marks.append((fr, "fade_out", picno, nx["frame"] - fr if nx else 0, us))
        elif op == "fade" and dos == "O7:1A93":                # FADE_IN(k) from show_picture, PIC(k) at its end
            shown = [x for x in steps[:i] if x["op"] == "show_picture"]
            k = shown[-1]["arg"] if shown else 0
            nx = next_frame(i)
            marks.append((fr, "fade_in", k, nx["frame"] - fr if nx else 0, us))
            if nx is not None:
                marks.append((nx["frame"], "pic", k, 0, nx["us"]))
            cur = ("pic", k)
        elif op == "text" and dos == "O7:196B":                # TEXT(j): a line's first draw (not a marker)
            j = next((x for x in steps[i + 1:] if x["op"] in ("text_line", "picture") or
                      (x["op"] == "text" and x["dos"] == "O7:196B")), None)
            if j is not None and j["op"] == "text_line":
                cur = ("text", j["arg"])
                marks.append((fr, "text", j["arg"], 0, us))
        elif op == "strip" and cur is not None and cur[0] == "text":   # CLEAR(j)
            cur = ("clear", cur[1])
            marks.append((fr, "clear", cur[1], 0, us))
        elif op == "state":                                    # BUILDING: the story over, the world running
            if cur is None or cur[0] != "building":
                cur = ("building", 0)
                marks.append((fr, "building", 0, 0, us))
        elif op == "fade" and dos == "R:01A8:0840":            # POST_FADE
            nx = next_frame(i)
            cur = ("post_fade", 0)
            marks.append((fr, "post_fade", 0, nx["frame"] - fr if nx else 0, us))
        elif op == "setup":                                    # SETUP
            cur = ("setup", 0)
            marks.append((fr, "setup", 0, 0, us))
    return marks


def mark_at(marks, frame):
    m = None
    for x in marks:
        if x[0] <= frame:
            m = x
    return m


def warp(table, phase, k, n, ln, cur):
    """BRIEF-bs.md 3.6's W, computed here from the logged table (fades 40 steps over 100 frames: tps 2)"""
    def ramp(start):
        step = 40 if ln == 0 or n >= ln else 40 * n // ln
        return start + 2 * step
    f = cur
    if phase == "pre":
        f = table["sw"][1]
    elif phase == "fade_in" and 1 <= k <= 8:
        f = ramp(table["sw"][k])
    elif phase == "pic" and 1 <= k <= 8:
        f = table["sw"][k] + 99
    elif phase == "text" and 1 <= k <= 44:
        f = table["ts"][k]
    elif phase == "clear" and 1 <= k <= 44:
        f = table["te"][k]
    elif phase == "fade_out" and 2 <= k <= 8:
        f = ramp(table["fo"][k - 1])
    elif phase == "building":
        f = table["te"][44]
    elif phase == "post_fade":
        f = ramp(table["fo"][8])
    elif phase == "setup":
        f = table["end"]
    return max(f, cur)


def check_bs(variant):
    out = outdir(variant, "bs")
    tl = lines(out / "timeline.log")
    if not check(tl is not None, "bs: timeline.log written"):
        return None
    all_steps = parse_steps(tl)
    steps = [x for x in all_steps if x["seq"] == 2]
    starts = [x for x in steps if x["op"] == "start"]
    seek = probe_us(tl, "SeekSequence enter ra 11E0:01AA")
    bend = probe_us(tl, "DestroySequencePlayer enter ra 11E0:01E8")
    start, fl, ev = bs_lines(tl)
    t0 = starts[0]["us"] if len(starts) == 1 else None
    ok = (start is not None and t0 is not None and len(seek) == 1 and start["us"] == seek[0] == t0 and
          start["frame"] == 1000 and len(start["sw"]) == 9 and len(start["fo"]) == 9 and len(start["ts"]) == 45 and
          start["ts"][1:] == sorted(start["ts"][1:]) and start["end"] == max(start["fo"]) + 101 and
          ev.get("show") == t0 and bend and ev.get("end") == bend[0] and ev.get("native") is not None and
          bend[0] <= ev["native"] < bend[0] + 2 * TICK_US and "off" not in ev and "failed" not in ev)
    if not check(ok, "bs: 1. `bs start` at t0 = %s us (SeekSequence ra 11E0:01AA at %s), table SW %s, FO %s, 44 texts, "
                     "end %s; `bs show` at %s, `bs end` at the core's Birth end %s, `bs native` at %s%s" % (
                         t0, seek[0] if seek else None, start["sw"][1:] if start else None,
                         start["fo"][1:] if start else None, start["end"] if start else None, ev.get("show"),
                         bend[0] if bend else None, ev.get("native"),
                         "" if "off" not in ev and "failed" not in ev else ": " + ev.get("off", ev.get("failed")))):
        return None
    marks = dos_marks(steps)
    bad = []
    prev = start["frame"] - 1
    for x in fl:
        m = mark_at(marks, x["dos"])
        if m is None or (m[1], m[2]) != (x["phase"], x["k"]) or x["dos"] - m[0] != x["n"] or m[3] != x["len"]:
            bad.append("dos frame %d: logged %s(%d) n %d len %d, step log %s" % (x["dos"], x["phase"], x["k"], x["n"],
                                                                                 x["len"], m))
        want = warp(start, x["phase"], x["k"], x["n"], x["len"], prev)
        if x["f"] != want:
            bad.append("dos frame %d %s(%d) n %d: f %d, W %d" % (x["dos"], x["phase"], x["k"], x["n"], x["f"], want))
        prev = x["f"]
    check(fl and not bad, "bs: 2. DOS Birth's marks rebuilt from its step log equal the %d `bs f` lines' marks, and each "
          "f equals W (3.6) from the table, non-decreasing%s" % (len(fl), "" if not bad else ": " + "; ".join(bad[:3])))
    lag = []
    miss = []
    for m in marks:
        hit = next((x for x in fl if x["dos"] >= m[0] and (x["phase"], x["k"]) == (m[1], m[2])), None)
        if hit is None:
            miss.append("%s(%d)" % (m[1], m[2]))
        else:
            lag.append(hit["us"] - m[4])
    count = {p: len([m for m in marks if m[1] == p]) for p in ("fade_in", "text", "clear", "post_fade", "setup")}
    caption = []
    for x in fl:
        want = x["k"] if x["phase"] == "text" else 0
        if x["text"] != want:
            caption.append("dos frame %d %s(%d): caption %d" % (x["dos"], x["phase"], x["k"], x["text"]))
    check(not miss and lag and max(lag) < 100000 and count == {"fade_in": 8, "text": 44, "clear": 43, "post_fade": 1,
                                                               "setup": 1} and not caption,
          "bs: 3. every DOS mark reached in the view (%s), within %s us of its instant; caption j shown exactly from "
          "line j's draw to its clear%s" % (", ".join("%s %d" % kv for kv in count.items()), max(lag) if lag else None,
                                             "" if not (miss or caption) else ": " + "; ".join((miss + caption)[:3])))
    ref = outdir(variant, "bs_ref")
    ca, cb = core_outputs(ref), core_outputs(out)
    sa = samples(ref / "profiles.log")
    sb = samples(out / "profiles.log")
    dos_eq = len(sa) > 0 and [(k, u, x.get("dos")) for k, u, x in sa] == [(k, u, x.get("dos")) for k, u, x in sb]
    outside = [(k, u) for k, u, x in sb if u < ev["show"] or u > ev["native"]]
    wa = {(k, u): x.get("windows") for k, u, x in sa}
    win_eq = outside and all(wa.get(ku) == x.get("windows") for k, u, x in sb for ku in [(k, u)] if ku in outside)
    during = [x.get("windows") != wa.get((k, u)) for k, u, x in sb if ev["show"] < u < ev["native"]]
    check(ca is not None and ca == cb and dos_eq and win_eq and any(during),
          "bs: 4. P0: the core outputs equal bs_ref's (%s core lines); the DOS samples equal bs_ref's; the Windows "
          "samples equal bs_ref's before `bs show` and after `bs native` (%d), and differ during the view (%d of %d)" % (
              len(ca[0]) if ca else None, len(outside), sum(during), len(during)))
    w = watches(tl, "bswatch")
    got = {f: w[f][1] for f in BS_GOLD if f in w and w[f][0] == t0 + frame_us(f)}
    GOT["bsgolden"] = got
    gold = dict(got) if RECORD else goldens("bsgolden")
    bad = [f for f in BS_GOLD if gold.get(f) is None or got.get(f) != gold.get(f)]
    check(len(gold) == len(BS_GOLD) and not bad,
          "bs: 5. the model goldens (Windows data + DOS listing (model)): the view's frame hashes at t0 + "
          "pdos_frame_us(k), k = %s, equal ext-timeline-golden.txt%s" % (", ".join(str(f) for f in BS_GOLD),
                                                                         "" if not bad else ": differ at %s" % bad))
    return ev


def check_bs_switch(variant):
    a = samples(outdir(variant, "bs") / "profiles.log")
    b = samples(outdir(variant, "bs_switch") / "profiles.log")
    r = samples(outdir(variant, "bs_ref") / "profiles.log")
    wa = [(k, u, x.get("windows")) for k, u, x in a]
    wb = [(k, u, x.get("windows")) for k, u, x in b]
    dr = [(k, u, x.get("dos")) for k, u, x in r]
    db = [(k, u, x.get("dos")) for k, u, x in b]
    first = next((i for i in range(min(len(wa), len(wb))) if wa[i] != wb[i]), None)
    end = lines(outdir(variant, "bs_switch") / "profiles.log", "end ") or [""]
    p = end[0].split()
    switches = int(p[p.index("switches") + 1]) if "switches" in p else 0
    ca = core_outputs(outdir(variant, "bs_ref"))
    cb = core_outputs(outdir(variant, "bs_switch"))
    check(len(wa) > 0 and wa == wb and dr == db and switches >= 1 and ca is not None and ca == cb,
          "bs_switch: 5. (T2) its %d Windows samples equal `bs`'s%s, its DOS samples equal bs_ref's, %d switches, its "
          "core outputs equal bs_ref's" % (len(wb), "" if first is None else " (first difference at sample %d)" % (
              first + 1), switches))


def check_bs_skip(variant):
    out = outdir(variant, "bs_skip")
    off = outdir(variant, "bs_skip_off")
    tl = lines(out / "timeline.log")
    if not check(tl is not None, "bs_skip: timeline.log written"):
        return
    start, fl, ev = bs_lines(tl)
    skip = probe_us(tl, "SetGameCursor enter ra 11E0:094E")
    bend = probe_us(tl, "DestroySequencePlayer enter ra 11E0:01E8")
    ok = (start is not None and skip and bend and ev.get("hold") == skip[0] and ev.get("end") == bend[0] and
          ev.get("native") is not None and bend[0] <= ev["native"] < bend[0] + 2 * TICK_US)
    check(ok, "bs_skip: 6. `bs hold` at the core's skip (SetGameCursor ra 11E0:094E, %s us), `bs end` at its Birth end "
              "(%s us), `bs native` at the next tick (%s us)" % (skip[0] if skip else None, bend[0] if bend else None,
                                                                 ev.get("native")))
    if not ok:
        return
    sa = samples(off / "profiles.log")
    sb = samples(out / "profiles.log")
    # D8: the replica's frame held from the hold to the hand-back (no `bs f` line, the end at the hold's f)
    moved = [x for x in fl if ev["hold"] <= x["us"] <= ev["native"]]
    f_hold = [l.split()[5] for l in tl if l.startswith("bs hold ")]
    f_end = [l.split()[5] for l in tl if l.startswith("bs end ")]
    wa = {(k, u): x.get("windows") for k, u, x in sa}
    after = [(k, u, x.get("windows")) for k, u, x in sb if u > ev["native"]]
    first = next((i for i, (k, u, w) in enumerate(after) if wa.get((k, u)) != w), None)
    ca, cb = core_outputs(off), core_outputs(out)
    check(not moved and f_hold and f_hold == f_end and after and first is None and ca is not None and ca == cb,
          "bs_skip: the replica held at f %s from the hold to the hand-back (%d `bs f` lines there), then the %d "
          "Windows samples equal bs_skip_off's (the virtual screen)%s; the core outputs equal bs_skip_off's (%s core "
          "lines)" % (f_hold[0] if f_hold else None, len(moved), len(after),
                      "" if first is None else " (first difference at %s us)" % after[first][1],
                      len(ca[0]) if ca else None))


RECORD = False


def adapt_rows(out):
    """adapt.log (the harness's D4c2 log of the DOS filter stage) -> [{"kind": first word, name: value}]"""
    rows = []
    for l in lines(out / "adapt.log") or []:
        p = l.split()
        if p:
            d = {"kind": p[0]}
            for i in range(1, len(p) - 1, 2):
                d[p[i]] = p[i + 1]
            rows.append(d)
    return rows


def check_hostkey(variant):
    """C.15.3 row 5 (7.8 mode, D4c2): a DOS key, T4 on the box and a title choice released by I4"""
    out = outdir(variant, "hostkey")
    tl = lines(out / "timeline.log")
    ci = lines(out / "coreinput.log")
    ad = adapt_rows(out)
    if not check(tl is not None and ci is not None and len(ad) > 0,
                 "hostkey: timeline.log, coreinput.log and adapt.log written"):
        return
    steps = [s for s in parse_steps(tl) if s["seq"] == 1]
    starts = [s for s in steps if s["op"] == "start"]
    dec = [d for d in ad if d["kind"] == "decide"]
    skips = [int(l.split()[-1]) for l in tl if l.startswith("probe SetGameCursor enter ra 11E0:08D7 ")]
    mz = [int(l.split()[-1]) for l in tl if l.startswith("probe MenuZ enter ra 11E0:0729 ")]
    mzx = [int(l.split()[-1]) for l in tl if l.startswith("probe MenuZ exit ra 11E0:0729 ")]
    birth = [int(l.split()[-1]) for l in tl if l.startswith("probe SeekSequence enter ra 11E0:01AA ")]
    if not check(len(starts) == 1 and len(dec) == 4 and len(skips) >= 1 and len(mz) >= 1 and len(mzx) >= 1,
                 "hostkey: one intro start, four decided user actions (%d), the core's skip probe, its title "
                 "MenuZ's entry and exit" % len(dec)):
        return
    t0 = starts[0]["us"]
    tk = int(dec[0]["virtual_us"])
    want_a = None
    for x in range(2, 320):
        f = tick_frame((21 * (x - 1)) // 4)
        if t0 + frame_us(f) > tk:
            want_a = f
            break
    a_end = [s for s in steps if s["op"] == "loop_a_end"]
    box = [s for s in steps if s["op"] == "title_box"]
    check(dec[0].get("row") == "I-intro/key/core-intro" and dec[0].get("dec") == "pass" and want_a is not None and
          len(a_end) == 1 and a_end[0]["frame"] == want_a and a_end[0]["us"] == t0 + frame_us(want_a) and
          a_end[0]["us"] < skips[0],
          "hostkey: view action source 2: the key decided at %d us (I-intro/key/core-intro, passed) ends loop A at "
          "its first key test after it, frame %s (%s), before the core's skip probe at %d us" % (
              tk, want_a, a_end[0]["frame"] if a_end else "none", skips[0]))
    check(len(box) == 1 and want_a is not None and box[0]["frame"] == want_a + DISSOLVE_FRAMES and
          box[0]["us"] == t0 + frame_us(want_a + DISSOLVE_FRAMES),
          "hostkey: the title box %d frames later (the dissolve, M10): frame %s" % (
              DISSOLVE_FRAMES, box[0]["frame"] if box else "none"))
    kd = [l.split() for l in ci if " msg 0100 " in l]
    check(len(kd) >= 1 and int(kd[0][2]) == tk and kd[0][6] == "0058" and skips[0] > tk,
          "hostkey: T5: the core receives the key (WM_KEYDOWN 58h at %s us) as its skip (the probe at %d us)" % (
              kd[0][2] if kd else "-", skips[0]))
    rows = [s for s in steps if s["op"] == "title_row"]
    check(len(box) == 1 and box[0]["us"] < mz[0] and [d.get("row") for d in dec[1:3]] == ["I-title/up-down/t4"] * 2 and
          all(d.get("dec") == "consume" for d in dec[1:3]) and len(rows) >= 2 and
          [r["arg"] for r in rows[:2]] == [1, 0] and rows[0]["us"] == int(dec[1]["virtual_us"]) and
          rows[1]["us"] == int(dec[2]["virtual_us"]),
          "hostkey: T4: the box at %s us before the core's title MenuZ (%d us); Down and Up consumed, the box's own "
          "row 1 and back to 0 at their instants" % (box[0]["us"] if box else "-", mz[0]))
    st = [d for d in ad if d["kind"] == "start"]
    rel = [d for d in ad if d["kind"] == "release"]
    evs = [d for d in ad if d["kind"] == "event"]
    end = [d for d in ad if d["kind"] == "end"]
    rel_us = int(rel[0]["virtual_us"]) if len(rel) == 1 else -1
    posts = [l.split() for l in ci if int(l.split()[2]) == rel_us]
    chosen = [s for s in steps if s["op"] == "title_chosen"]
    check(dec[3].get("row") in ("I-title/return-space/core-intro", "I-title/return-space/core-wait") and
          len(st) == 1 and st[0].get("pred") == "1" and st[0].get("arg") == "1" and len(rel) == 1 and rel_us >= mz[0] and
          [(e.get("type"), e.get("vk")) for e in evs] == [("1", "0053"), ("2", "0053"), ("1", "000D"), ("2", "000D")] and
          [(p[4], p[6]) for p in posts] == [("0100", "0053"), ("0101", "0053"), ("0100", "000D"), ("0101", "000D")],
          "hostkey: I4: Return on the box (%s) waits for the ready title MenuZ; released at sync %s, %s us (MenuZ "
          "entered at %d us): S and Return, posted there" % (
              dec[3].get("row"), rel[0].get("sync") if rel else "-", rel_us, mz[0]))
    check(len(chosen) >= 1 and chosen[0]["arg"] == 0 and mzx[0] >= rel_us and len(birth) >= 1 and birth[0] > mzx[0] and
          len(end) == 1 and end[0].get("starts") == "1" and end[0].get("releases") == "1" and end[0].get("done") == "1" and
          end[0].get("refused") == "0" and all(end[0].get(k) == "0" for k in
                                               ("cancel_action", "cancel_timeout", "cancel_state", "cancel_overflow")),
          "hostkey: the core chooses item 0 at %d us (title_chosen %s) and starts Birth; adapt.log end: %s" % (
              mzx[0], chosen[0]["arg"] if chosen else "-",
              " ".join("%s %s" % (k, end[0].get(k)) for k in ("starts", "releases", "done", "cancel_timeout"))
              if end else "none"))


C_FADE = 30                                # R:01A8:05B6: R:0000:04D4(5, ...): 5 fade steps x 6 frames (M5)


def check_custom(variant):
    """extension D5e: Customize World from the DOS title box (SCENES 7.4, C.12.7)"""
    out = outdir(variant, "custom")
    tl = lines(out / "timeline.log")
    ad = adapt_rows(out)
    if not check(tl is not None and len(ad) > 0, "custom: timeline.log and adapt.log written"):
        return
    steps = parse_steps(tl)
    chosen = [s for s in steps if s["seq"] == 1 and s["op"] == "title_chosen"]
    cs = [s for s in steps if s["seq"] == 3]
    start = [s for s in cs if s["op"] == "custom"]
    pic = [s for s in cs if s["op"] == "custom_pic"]
    ptr = [s for s in cs if s["op"] == "pointer"]
    boxes = [s for s in cs if s["op"] == "custom_box"]
    nexts = [s for s in cs if s["op"] == "custom_next"]
    ends = [s for s in cs if s["op"] == "custom_end"]
    birth = [int(l.split()[-1]) for l in tl if l.startswith("probe SeekSequence enter ra 11E0:01AA ")]
    t0 = start[0]["us"] if len(start) == 1 else -1
    check(len(chosen) == 1 and chosen[0]["arg"] == 3 and len(start) == 1 and start[0]["dos"] == "R:01A8:0591" and
          t0 >= chosen[0]["us"] and len(pic) == 1 and pic[0]["frame"] == C_FADE + 1 and
          pic[0]["us"] == t0 + frame_us(C_FADE + 1) and len(ptr) == 1 and ptr[0]["frame"] == C_FADE + 1 and
          len(boxes) >= 1 and boxes[0]["arg"] == 0 and boxes[0]["dos"] == "R:01A8:064F" and
          boxes[0]["us"] >= pic[0]["us"],
          "custom: the title choice %s, the transition from %d us; the picture and the pointer at frame %s (DOS "
          "listing (model): %d + 1, the session's first fade), the first question's box at %s us" % (
              chosen[0]["arg"] if chosen else "-", t0, pic[0]["frame"] if pic else "none", C_FADE,
              boxes[0]["us"] if boxes else "-"))
    dec = [d for d in ad if d["kind"] == "decide" and d.get("row", "").startswith("I-custom/")]
    want = ["I-custom/choose/core-ready"] * 3 + ["I-custom/choose-last/core-ready"]
    later = [b for b in boxes if b["arg"] > 0]
    ok = [d.get("row") for d in dec] == want and [n["arg"] for n in nexts] == [0, 1, 2, 3] and \
        [b["arg"] for b in later] == [1, 2, 3] and \
        all(int(d["virtual_us"]) == n["us"] for d, n in zip(dec, nexts)) and \
        all(b["us"] == n["us"] for b, n in zip(later, nexts)) and len(ends) == 1 and len(nexts) == 4 and \
        ends[0]["us"] >= nexts[3]["us"] and len(birth) >= 1 and birth[0] > ends[0]["us"]
    check(ok, "custom: the four Returns (%s), the next question at each instant (%s), custom_end at %s us, then "
          "Birth at %s us" % (" ".join(d.get("row", "-") for d in dec), " ".join(str(n["arg"]) for n in nexts),
                              ends[0]["us"] if ends else "-", birth[0] if birth else "-"))
    shows = tick_shows(out, ("tick", "view"))
    after = [s for s in shows if chosen and s[0] >= chosen[0]["us"]]
    check(len(after) > 0 and all((w, h) == (320, 200) for _u, w, h in after),
          "custom: every show from the title choice to the run's end is the 320x200 N frame (%d shows, %d others)" % (
              len(after), len([s for s in after if (s[1], s[2]) != (320, 200)])))


# ---- extension D7j (BRIEF-d7.md unit D7j; the palace's reveal and the return's fade) ----------------------------------
def palace_prepare():
    """the palace route's save: an edited copy of build/gamedata's CAE3540B.SAV (aliveCivsMask 3) beside the scripts,
    seeded into the run as PALACE.SAV and answered to the Open dialog"""
    sys.path.insert(0, str(HERE))
    import saveedit    # noqa: E402
    save = SCRIPTS / PALACE_SAVE
    saveedit.edit(IN / "gamedata" / "CAE3540B.SAV", save, [("aliveCivsMask", 3)])
    seed = ["--seed-file", "%s=%s" % (save, PALACE_SAVE), "--file-answer", PALACE_SAVE]
    RUNS["palace"] = ("host:palace", PALACE_MS, PALACE_OPTS + seed)
    RUNS["palace_view"] = ("host:palace_view", PALACE_VIEW_MS, PALACE_OPTS + seed)


def check_palace(variant):
    """extension D7j: the palace improvement in the DOS profile (SCENES-PLAY 7.8): its steps, the reveal G#10(1, 20) on
    its own grid, the end and the return's fade from black (decision 3), the N frame"""
    out = outdir(variant, "palace")
    tl = lines(out / "timeline.log")
    ad = adapt_rows(out)
    if not check(tl is not None and len(ad) > 0, "palace: timeline.log and adapt.log written"):
        return
    steps = parse_steps(tl)

    def one(seq, op):
        got = [s for s in steps if s["seq"] == seq and s["op"] == op]
        return got[0] if len(got) == 1 else None
    pal, prm, cho = one(1, "palace"), one(1, "palace_prompt"), one(1, "palace_choice")
    pre, sty = one(1, "palace_preview"), one(1, "palace_style")
    rev, rend = one(4, "palace_reveal"), one(4, "palace_reveal_end")
    end, ret, fend = one(1, "palace_end"), one(3, "return"), one(3, "return_fade_end")
    dec = [d for d in ad if d["kind"] == "decide" and d.get("row", "").startswith("I-palace/")]
    rows = [d.get("row") for d in dec]
    dus = [int(d["virtual_us"]) for d in dec]
    check(None not in (pal, prm, cho, pre, sty) and pal["dos"] == "O17:0000" and pal["arg"] == 124 and
          pal["us"] <= prm["us"] <= cho["us"] and rows[:2] == ["I-palace/key"] * 2 and cho["arg"] == 3 and
          cho["us"] == dus[0] and pre["arg"] == 1 and pre["us"] == cho["us"] and sty["arg"] == 0 and
          sty["us"] == dus[1],
          "palace: palace (O17:0000, row 124) at %s us, the prompt, palace_choice %s and palace_preview %s at the "
          "first key's decision, palace_style %s at the second's (%s)" % (
              pal["us"] if pal else "-", cho["arg"] if cho else "-", pre["arg"] if pre else "-",
              sty["arg"] if sty else "-", " ".join(r or "-" for r in rows[:2])))
    check(None not in (sty, rev, rend) and rev["us"] == sty["us"] and rev["frame"] == 0 and
          rev["dos"] == "O17:0780" and rev["arg"] == 20 and rend["frame"] == P_REVEAL and rend["arg"] == P_REVEAL and
          rend["us"] == rev["us"] + frame_us(P_REVEAL) and len(rows) >= 3 and rows[2] == "I-palace/busy" and
          dec[2].get("dec") == "consume" and rev["us"] < dus[2] < rend["us"],
          "palace: the reveal G#10(1, 20) from the style's instant %s us to frame %s at %s us (DOS listing (model): "
          "%d frames, M10); the key during it %s and the reveal not cut short" % (
              rev["us"] if rev else "-", rend["frame"] if rend else "-", rend["us"] if rend else "-", P_REVEAL,
              "consumed by " + rows[2] if len(rows) >= 3 else "not decided"))
    check(None not in (rend, end, ret, fend) and len(rows) == 4 and rows[3] == "I-palace/wait-key" and
          end["us"] == dus[3] > rend["us"] and end["dos"] == "O17:07DC" and end["arg"] == 1 and
          ret["us"] == end["us"] and ret["dos"] == "R:0238:1B44" and ret["arg"] == 1 and fend["frame"] == P_FADE and
          fend["us"] == ret["us"] + frame_us(P_FADE),
          "palace: the last key (%s) ends it: palace_end (O17:07DC, exit kind %s) at %s us, the return from black "
          "(R:0238:1B44) there and its fade's end at frame %s, %s us (%d frames, M5)" % (
              rows[3] if len(rows) >= 4 else "-", end["arg"] if end else "-", end["us"] if end else "-",
              fend["frame"] if fend else "-", fend["us"] if fend else "-", P_FADE))
    shows = tick_shows(out, ("tick", "view"))
    during = [s for s in shows if pal and end and pal["us"] <= s[0] < end["us"]]
    after = [s for s in shows if end and s[0] > end["us"]]
    check(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(after) > 0 and
          all((w, h) != (320, 200) for _u, w, h in after),
          "palace: the 320x200 N frame from the palace's start to its end (%d shows), the A frame after it (%d shows)" % (
              len(during), len(after)))


def check_palace_view(variant):
    """extension D7j: the palace view (R:0403:0796, row 104) opened from the Status window and closed by a key"""
    out = outdir(variant, "palace_view")
    tl = lines(out / "timeline.log")
    ad = adapt_rows(out)
    if not check(tl is not None and len(ad) > 0, "palace_view: timeline.log and adapt.log written"):
        return
    steps = parse_steps(tl)

    def one(seq, op):
        got = [s for s in steps if s["seq"] == seq and s["op"] == op]
        return got[0] if len(got) == 1 else None
    pal, end, ret, fend = one(1, "palace"), one(1, "palace_end"), one(3, "return"), one(3, "return_fade_end")
    dec = [d for d in ad if d["kind"] == "decide"]
    press = [d for d in dec if d.get("row") == "I-play/press" and int(d["virtual_us"]) >= 27000000]
    wait = [d for d in dec if d.get("row", "").startswith("I-palace/")]
    check(None not in (pal, end, ret, fend) and len(press) == 1 and pal["dos"] == "R:0403:0796" and
          pal["arg"] == 104 and pal["us"] > int(press[0]["virtual_us"]) and
          [d.get("row") for d in wait] == ["I-palace/wait-key"] and
          0 <= end["us"] - int(wait[0]["virtual_us"]) < 50000 and
          end["dos"] == "R:0403:0826" and end["arg"] == 1 and ret["us"] == end["us"] and
          ret["dos"] == "R:0238:1B44" and ret["arg"] == 1 and fend["frame"] == P_FADE and
          fend["us"] == ret["us"] + frame_us(P_FADE) and
          not [s for s in steps if s["op"] in ("palace_prompt", "palace_choice", "palace_reveal")],
          "palace_view: the click on the Status window's palace (I-play/press) opens the view (R:0403:0796, row 104) "
          "at %s us; the key in its wait (%s) ends it (R:0403:0826, exit kind %s) at %s us, the return's fade from "
          "black to frame %s (%d frames, M5)" % (
              pal["us"] if pal else "-", " ".join(d.get("row", "-") for d in wait) or "not decided",
              end["arg"] if end else "-", end["us"] if end else "-", fend["frame"] if fend else "-", P_FADE))
    shows = tick_shows(out, ("tick", "view"))
    during = [s for s in shows if pal and end and pal["us"] <= s[0] < end["us"]]
    after = [s for s in shows if end and s[0] > end["us"]]
    check(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(after) > 0 and
          all((w, h) != (320, 200) for _u, w, h in after),
          "palace_view: the 320x200 N frame from the view's start to its end (%d shows), the A frame after it (%d "
          "shows)" % (len(during), len(after)))
# ---- end of extension D7j ----


# ---- extension D7l (BRIEF-d7.md unit D7l; the spaceship screen's slots and its end) -----------------------------------
def space_prepare():
    """the spaceship route's save: an edited copy of build/gamedata's CAE3540B.SAV (spaceshipFlags |= 200h, as
    scenarios.py's SHIP.SAV) beside the scripts, seeded into the run as SHIP.SAV and answered to the Open dialog"""
    sys.path.insert(0, str(HERE))
    import saveedit    # noqa: E402
    save = SCRIPTS / SPACE_SAVE
    saveedit.edit(IN / "gamedata" / "CAE3540B.SAV", save, [("spaceshipFlags", "|=0x200")])
    seed = ["--seed-file", "%s=%s" % (save, SPACE_SAVE), "--file-answer", SPACE_SAVE]
    RUNS["space"] = ("host:space", SPACE_MS, PALACE_OPTS + seed)


def check_space(variant):
    """extension D7l: the spaceship screen in the DOS profile (SCENES-PLAY 7.16): its open with the five slots on its
    own timeline, the end by I-space/end with the slots stopped and the return's fade from black (decision 3), the N
    frame"""
    out = outdir(variant, "space")
    tl = lines(out / "timeline.log")
    ad = adapt_rows(out)
    if not check(tl is not None and len(ad) > 0, "space: timeline.log and adapt.log written"):
        return
    steps = parse_steps(tl)

    def one(seq, op):
        got = [s for s in steps if s["seq"] == seq and s["op"] == op]
        return got[0] if len(got) == 1 else None
    sp, end, ret, fend = one(1, "space"), one(1, "space_end"), one(3, "return"), one(3, "return_fade_end")
    slots = [s for s in steps if s["seq"] == 3 and s["op"] == "space_slot"]
    setup = [s for s in steps if s["seq"] == 3 and s["op"] == "cycle_setup"]
    start = [s for s in steps if s["seq"] == 3 and s["op"] == "cycle_start"]
    stop = [s for s in steps if s["seq"] == 3 and s["op"] == "cycle_stop"]
    check(sp is not None and sp["dos"] == "O18:0000" and sp["arg"] == 78 and
          [s["arg"] for s in slots] == SPACE_SLOTS and all(s["us"] == sp["us"] for s in slots + setup + start) and
          [s["arg"] for s in setup] == [1, 2, 3, 4, 5] and [s["arg"] for s in start] == [1, 2, 3, 4, 5] and
          all(s["dos"] == "O18:0157" for s in start),
          "space: the open (O18:0000, row %s) at %s us with the five slots' rates %s, their setup and start at that "
          "instant on the screen's own timeline (sequence 3)" % (
              sp["arg"] if sp else "-", sp["us"] if sp else "-", [s["arg"] for s in slots]))
    dec = [d for d in ad if d["kind"] == "decide" and d.get("row", "").startswith("I-space/")]
    rows = [d.get("row") for d in dec]
    check(None not in (sp, end, ret, fend) and rows == ["I-space/end"] and
          0 <= end["us"] - int(dec[0]["virtual_us"]) < 50000 and end["dos"] == "O18:016D" and end["arg"] == 1 and
          [s["arg"] for s in stop] == [1, 2, 3, 4, 5] and all(s["us"] == end["us"] for s in stop) and
          ret["us"] == end["us"] and ret["dos"] == "R:0238:1B44" and ret["arg"] == 1 and fend["frame"] == P_FADE and
          fend["us"] == ret["us"] + frame_us(P_FADE),
          "space: the Space (%s) ends it: space_end (O18:016D, exit kind %s) at %s us with the five slots stopped, the "
          "return from black (R:0238:1B44) there and its fade's end at frame %s (%d frames, M5)" % (
              " ".join(r or "-" for r in rows) or "not decided", end["arg"] if end else "-",
              end["us"] if end else "-", fend["frame"] if fend else "-", P_FADE))
    shows = tick_shows(out, ("tick", "view"))
    # after the open's instant: a tick at that instant may show the frame before it (the scene's view follows it)
    during = [s for s in shows if sp and end and sp["us"] < s[0] < end["us"]]
    after = [s for s in shows if end and s[0] > end["us"]]
    check(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(after) > 0 and
          all((w, h) != (320, 200) for _u, w, h in after),
          "space: the 320x200 N frame from the screen's open to its end (%d shows), the A frame after it (%d shows)" % (
              len(during), len(after)))
# ---- end of extension D7l ----


# ---- extension D7n (BRIEF-d7.md unit D7n; the conquered leaders' fades and dissolve) --------------------------------
def conquest_prepare():
    """the conquest route's save: an edited copy of build/gamedata's CAE3540B.SAV (ext_adapt.py's D7N_CONQ_EDITS)
    beside the scripts, seeded into the run as CONQUEST.SAV and answered to the Open dialog"""
    sys.path.insert(0, str(HERE))
    import saveedit    # noqa: E402
    save = SCRIPTS / CONQ_SAVE
    saveedit.edit(IN / "gamedata" / "CAE3540B.SAV", save, CONQ_EDITS)
    seed = ["--seed-file", "%s=%s" % (save, CONQ_SAVE), "--file-answer", CONQ_SAVE]
    RUNS["conquest"] = ("host:conquest", CONQ_MS, CONQ_OPTS + seed)


def check_conquest(variant):
    """extension D7n: the conqueror ending's leaders in the DOS profile (SCENES-PLAY 7.17): each leader's fades and
    dissolve on its own grid (TX), the final panel, the end and the N frame"""
    out = outdir(variant, "conquest")
    tl = lines(out / "timeline.log")
    if not check(tl is not None, "conquest: timeline.log written"):
        return
    steps = parse_steps(tl)
    rep_ = [s for s in steps if s["seq"] == 1 and s["op"] == "report" and s["arg"] == 114]
    check(len(rep_) == 1 and rep_[0]["dos"] == "O9:0DDE" and rep_[0]["us"] > CONQ_CHORD * 1000,
          "conquest: the ending's open (O9:0DDE, row 114) at %s us" % ([s["us"] for s in rep_] or "-"))
    # each leader: its steps from its conq_leader to the next leader's `start` (sequence 3)
    seq3 = [s for s in steps if s["seq"] == 3 and rep_ and s["us"] >= rep_[0]["us"]]
    starts = [i for i, s in enumerate(seq3) if s["op"] == "conq_leader"]
    leaders = []
    for k, i in enumerate(starts):
        j = starts[k + 1] if k + 1 < len(starts) else len(seq3)
        leaders.append(seq3[i:j])
    check([ld[0]["arg"] for ld in leaders] == CONQ_PORTRAITS and all(ld[0]["dos"] == "O9:0F79" for ld in leaders),
          "conquest: the leaders O9:0F79 of portraits %s" % [ld[0]["arg"] for ld in leaders])
    for k, ld in enumerate(leaders):
        t0 = ld[0]["us"]

        def one(op, dos=None):
            got = [s for s in ld if s["op"] == op and (dos is None or s["dos"] == dos)]
            return got[0] if len(got) == 1 else None
        fo, head, fi, tro = one("fade", "O9:1079"), one("conq_head"), one("fade", "O9:124C"), one("conq_trophy")
        dis, shown = one("conq_dissolve"), one("conq_shown")
        ok = (None not in (fo, head, fi, tro, dis, shown) and ld[0]["frame"] == 0 and fo["frame"] == 0 and
              fo["arg"] == 5 and head["frame"] == CONQ_OUT and head["us"] == t0 + frame_us(CONQ_OUT) and
              fi["frame"] == CONQ_OUT and fi["arg"] == 8 and tro["frame"] == CONQ_OUT + CONQ_IN and
              tro["us"] == t0 + frame_us(CONQ_OUT + CONQ_IN) and tro["arg"] == CONQ_PLACES[k] and
              dis["arg"] == 0x1E and dis["frame"] >= tro["frame"] and
              shown["frame"] == dis["frame"] + CONQ_DISSOLVE and shown["us"] == t0 + frame_us(shown["frame"]))
        check(ok, "conquest: leader %d: the fade to black (O9:1079, 5 steps) to frame %s, the head at %s us, the "
              "fade-in (O9:124C, 8 steps) to frame %s (trophy place %s), the dissolve G#10(1, 1Eh) from frame %s "
              "shown whole at frame %s, %s us (DOS listing (model): %d, %d and %d frames, M5, M10)" % (
                  k, head["frame"] if head else "-", head["us"] if head else "-", tro["frame"] if tro else "-",
                  tro["arg"] if tro else "-", dis["frame"] if dis else "-", shown["frame"] if shown else "-",
                  shown["us"] if shown else "-", CONQ_OUT, CONQ_IN, CONQ_DISSOLVE))
    fin = [s for s in steps if s["seq"] == 1 and s["op"] == "conq_final"]
    end = [s for s in steps if s["seq"] == 1 and s["op"] == "report_end" and rep_ and s["us"] > rep_[0]["us"]]
    shown_us = [s["us"] for s in seq3 if s["op"] == "conq_shown"]
    last = shown_us[-1] if shown_us else None
    check(len(fin) == 1 and fin[0]["arg"] == 2 and last is not None and fin[0]["us"] >= last and len(end) >= 1 and
          end[0]["arg"] == 1 and end[0]["us"] >= 60000000,
          "conquest: conq_final (O9:0E5B, %s trophies) at %s us after the leaders, the end (exit kind %s) at %s us" % (
              fin[0]["arg"] if fin else "-", fin[0]["us"] if fin else "-", end[0]["arg"] if end else "-",
              end[0]["us"] if end else "-"))
    shows = tick_shows(out, ("tick", "view"))
    during = [s for s in shows if rep_ and end and rep_[0]["us"] < s[0] < end[0]["us"]]
    check(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during),
          "conquest: the 320x200 N frame from the ending's open to its end (%d shows)" % len(during))
# ---- end of extension D7n ----


# ---- extension D7i (BRIEF-d7.md unit D7i; the discovery's fade-in) -----------------------------------------------------
def discovery_prepare():
    """the discovery route's save: an edited copy of build/gamedata's CAE3540B.SAV (ext_adapt.py's d7i-disc edits)
    beside the scripts, seeded into the run as DISCOVER.SAV and answered to the Open dialog"""
    sys.path.insert(0, str(HERE))
    import saveedit    # noqa: E402
    save = SCRIPTS / DISC_SAVE
    saveedit.edit(IN / "gamedata" / "CAE3540B.SAV", save, DISC_EDITS)
    seed = ["--seed-file", "%s=%s" % (save, DISC_SAVE), "--file-answer", DISC_SAVE]
    RUNS["discovery"] = ("host:discovery", DISC_MS, PALACE_OPTS + seed)


def check_discovery(variant):
    """extension D7i: the discovery (SCENES-PLAY 7.11) in the DOS profile: its picture at the dialog's opening, the
    30-step fade-in (TX) on the scene's own grid, its end at the key; the N frame while it shows"""
    out = outdir(variant, "discovery")
    tl = lines(out / "timeline.log")
    if not check(tl is not None, "discovery: timeline.log written"):
        return
    steps = parse_steps(tl)
    news = [s for s in steps if s["seq"] == 3 and s["op"] == "news"]
    t0 = news[0]["us"] if news else None
    check(len(news) == 1 and news[0]["dos"] == "R:0ADE:1584" and news[0]["arg"] == 23 and news[0]["frame"] == 0,
          "discovery: the open (R:0ADE:1584, row 23) at %s us" % ([s["us"] for s in news] or "-"))
    fade = [s for s in steps if s["seq"] == 3 and s["op"] == "fade" and s["dos"] == "R:0ADE:198C"]
    faded = [s for s in steps if s["seq"] == 3 and s["op"] == "disc_faded"]
    check(len(fade) == 1 and fade[0]["frame"] == 0 and fade[0]["us"] == t0 and fade[0]["arg"] == DISC_STEPS and
          len(faded) == 1 and faded[0]["frame"] == DISC_FRAMES and t0 is not None and
          faded[0]["us"] == t0 + frame_us(DISC_FRAMES),
          "discovery: the fade (R:0ADE:198C, %s steps) from frame %s at the open, ended at frame %s, %s us (DOS "
          "listing (model): %d frames, M5)" % (fade[0]["arg"] if fade else "-", fade[0]["frame"] if fade else "-",
                                               faded[0]["frame"] if faded else "-", faded[0]["us"] if faded else "-",
                                               DISC_FRAMES))
    end = [s for s in steps if s["seq"] == 3 and s["op"] == "news_end"]
    check(len(end) == 1 and end[0]["arg"] == 0 and end[0]["us"] >= 36000000,
          "discovery: the end (news_end, no exit fade) at %s us, at the key" % ([s["us"] for s in end] or "-"))
    shows = tick_shows(out, ("tick", "view"))
    during = [s for s in shows if t0 is not None and end and t0 <= s[0] < end[0]["us"]]
    after = [s for s in shows if end and s[0] > end[0]["us"]]
    # after it the advance's page (CompleteResearch -> ShowCivilopediaEntry) is D7h's DOS Civilopedia page, an N view
    page = [s for s in steps if s["seq"] == 1 and s["op"] == "pedia_page" and end and s["us"] >= end[0]["us"]]
    check(len(during) > 0 and all((w, h) == (320, 200) for _u, w, h in during) and len(page) > 0 and
          page[0]["dos"] == "O8:062A" and all((w, h) == (320, 200) for _u, w, h in after),
          "discovery: the 320x200 N frame from the open to its end (%d shows), then the advance's DOS Civilopedia "
          "page (pedia_page %s at %s us; %d N shows)" % (len(during), page[0]["dos"] if page else "-",
                                                         page[0]["us"] if page else "-", len(after)))
# ---- end of extension D7i ----


def main():
    global RECORD, IN, OUT, EXE, DOSDATA, SCRIPTS, COMMON
    representative = False                  # extension D7o (decision 13)
    argv = sys.argv[1:]
    variant = argv.pop(0) if argv and argv[0] in ("Checked", "Release", "Asan") else "Checked"
    group = "base"
    while argv:
        a = argv.pop(0)
        if a == "--record":
            RECORD = True
        elif a == "--group" and argv and argv[0] in ("base", "bs"):
            group = argv.pop(0)
        elif a == "--representative":
            representative = True
        elif a in ("--exe", "--root", "--port") and argv:
            v = pathlib.Path(argv.pop(0)).resolve()
            if a == "--exe":
                EXE = v
            elif a == "--root":
                OUT = v
            else:
                IN = v / "build"
        else:
            print(__doc__)
            return 2
    DOSDATA = IN / "dosdata"
    SCRIPTS = OUT / "timeline" / "scripts"
    COMMON = ["--dos-data", str(DOSDATA), "--profile-samples", "100", "--presented", "1"]
    if group == "bs":
        return main_bs(variant)
    if not (DOSDATA / "CIV.EXE").exists():
        print("ext_timeline.py: build\\dosdata\\CIV.EXE missing")
        return 2
    SCRIPTS.mkdir(parents=True, exist_ok=True)
    for n, text in SCRIPT_TEXT.items():
        (SCRIPTS / (n + ".script")).write_text(text, encoding="utf-8")
    for n, text in HOST_TEXT.items():
        (SCRIPTS / (n + ".hostinput")).write_text(text, encoding="utf-8")
    palace_prepare()                        # extension D7j
    space_prepare()                         # extension D7l
    conquest_prepare()                      # extension D7n
    discovery_prepare()                     # extension D7i
    if representative:
        RUNS.pop("palace_view", None)       # extension D7o (decision 13): palace represents D7j's family
    status = {}
    # at most test.cmd's cpu=7 for this section at once (2026-10-29: its 13 runs had outgrown the declaration)
    with concurrent.futures.ThreadPoolExecutor(max_workers=min(len(RUNS), 7)) as ex:
        for name, rc in ex.map(lambda n: execute(variant, n), list(RUNS)):
            status[name] = rc
    check(all(rc == 0 for rc in status.values()), "runs %s end without a fault or an unlisted record "
          "(exit %s)" % (", ".join(RUNS), ", ".join("%s %s" % (n, status[n]) for n in RUNS)))
    check_start(variant)
    check_switch(variant)
    check_key(variant)
    check_burn(variant)
    check_birth(variant)
    check_birth_switch(variant)
    check_birth_skip(variant)
    check_hostkey(variant)
    check_custom(variant)                   # extension D5e
    check_palace(variant)                   # extension D7j
    if "palace_view" in RUNS:               # extension D7o: not with --representative
        check_palace_view(variant)          # extension D7j
    check_space(variant)                    # extension D7l
    check_conquest(variant)                 # extension D7n
    check_discovery(variant)                # extension D7i
    if RECORD:
        record_goldens()
    print("EXT_TIMELINE_OK" if failed == 0 else "EXT_TIMELINE_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


def main_bs(variant):
    """extension BS3 (`--group bs`): the Birth synchronisation's runs and checks"""
    if not (DOSDATA / "CIV.EXE").exists():
        print("ext_timeline.py: build\\dosdata\\CIV.EXE missing")
        return 2
    SCRIPTS.mkdir(parents=True, exist_ok=True)
    for n, text in BS_SCRIPT_TEXT.items():
        (SCRIPTS / (n + ".script")).write_text(text, encoding="utf-8")
    status = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(BS_RUNS)) as ex:
        for name, rc in ex.map(lambda n: execute(variant, n), list(BS_RUNS)):
            status[name] = rc
    check(all(rc == 0 for rc in status.values()), "runs %s end without a fault or an unlisted record (exit %s)" % (
        ", ".join(BS_RUNS), ", ".join("%s %s" % (n, status[n]) for n in BS_RUNS)))
    check_bs(variant)
    check_bs_switch(variant)
    check_bs_skip(variant)
    if RECORD:
        record_goldens()
    print("EXT_TIMELINE_OK" if failed == 0 else "EXT_TIMELINE_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
