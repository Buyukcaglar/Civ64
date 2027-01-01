"""adapters.py - the DOS profile's adapter table, version 2 (extension D4c1; ext-d1-draft-C.md C.12.4).

    C:/Python314/python -B claude/port/gen/dos/adapters.py check   ADAPT_OK rows N, or ADAPT_FAILED=n
    C:/Python314/python -B claude/port/gen/dos/adapters.py gen     rewrites DOS-PROFILE.md 1.7.2
    C:/Python314/python -B claude/port/gen/dos/adapters.py print   the generated section (stdout)

The rows the filter stage executes are data in present/dos/pdos_adapt_tab.c (ROW(...) entries and the
q_* step sequences); docs/DOS-PROFILE.md section 1.7.2 is generated from them between the markers
`<!-- adapters.py: begin -->` and `<!-- adapters.py: end -->` (`gen` inserts the section before
"### 1.8 Counts" when the markers are missing).  `check` (test.cmd) fails when:
  - the document's section differs from the generation (the first differing line is printed);
  - a row id repeats, a row's adapter (the id before the first '/') is not named in DOS-PROFILE.md 0.3,
    a constant is not one of present/dos/pdos_adapt.h's PDOS_AS_ / PDOS_AC_ / PDOS_AA_ / PDOS_DEC_ /
    PDOS_AV_ / PDOS_I5_ names, or a row references an unknown step sequence;
  - a STEPS row has no steps or another row has some; a step has more acts than PDOS_STEP_ACTS, more
    events than PDOS_PEND_EVENTS, or a translation more steps than PDOS_PEND_STEPS; the user's own
    press (OWN) is not in the first step; a row with a press that passes has no class X (frame 1) or,
    extension D6f, its scenes are frame 2's (PLAY, AMENU, AMSG, ANONE) and its class is not A (extension D7b:
    class P is allowed for the scene REPORT_INFO, Intelligence's wait for INFO; extension D7j: class W also passes
    in W_SCENES, the palace); extension D7d: a press the
    city screen decides (PDOS_DEC_CITY) has class W (extension D7f: the DOS boxes' PDOS_DEC_RLIST
    translations are pdos_adapt.c's q_rd_* steps, not table rows);
  - a generated cell holds '|' or a Windows code address SSSS:OOOO (gen/obs_tables.py reads the
    document for call sites: Windows call sites are named by function only).
Read-only except `gen` (docs/DOS-PROFILE.md).  Never reads DOS data.
"""
from __future__ import annotations

import os
import re
import sys

PORT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
TAB = os.path.join(PORT, "present", "dos", "pdos_adapt_tab.c")
HDR = os.path.join(PORT, "present", "dos", "pdos_adapt.h")
DOC = os.path.join(PORT, "docs", "DOS-PROFILE.md")
BEGIN = "<!-- adapters.py: begin -->"
END = "<!-- adapters.py: end -->"
ANCHOR = "### 1.8 Counts"
ADDR = re.compile(r"(?<![:\w])(1[0-2][0-9A-F]{2}):([0-9A-F]{4})(?![:\w])")   # gen/obs_tables.py's

SCENES = [("PDOS_AS_PAN", "intro: pan, no DOS key pending"),
          ("PDOS_AS_LATE", "intro: pan with a key pending, logo wait, reveal, hold"),
          ("PDOS_AS_DISSOLVE", "intro: dissolve"),
          ("PDOS_AS_BOX", "title box shown"),
          ("PDOS_AS_CHOSEN", "title box chosen"),
          ("PDOS_AS_HOLD", "no box after a shortcut"),
          ("PDOS_AS_BIRTH", "Birth view, core in Birth"),
          ("PDOS_AS_NONE", "an N scene without a row"),
          ("PDOS_AS_RMENU", "a re-skinned menu box on top"),
          ("PDOS_AS_SETUP0", "the DOS difficulty page"),          # extension D5c (pdos_scn_setup.h)
          ("PDOS_AS_SETUP1", "the DOS competition page"),
          ("PDOS_AS_SETUP2", "the DOS tribe page"),
          ("PDOS_AS_SRESULT", "a setup result screen"),
          ("PDOS_AS_SFADE", "the post-Birth fade"),
          ("PDOS_AS_TEXT", "a DOS name page"),                    # extension D5d (pdos_scn_setup.h)
          ("PDOS_AS_WAIT", "the DOS introduction text (dialog 151) or the spaceship arrival"),   # extension D5d
          # (pdos_scn_init.h); extension D7l2 (pdos_scn_space.h)
          ("PDOS_AS_CFADE", "the Customize transition"),             # extension D5e (pdos_scn_custom.h)
          ("PDOS_AS_CUSTOM", "a Customize question 1..3"),
          ("PDOS_AS_CUSTOM3", "the fourth Customize question"),
          ("PDOS_AS_HELP", "the DOS help screen over Customize"),
          ("PDOS_AS_FAME", "the DOS Hall of Fame"),                 # extension D5f (pdos_scn_fame.h)
          ("PDOS_AS_PLAY", "A canvas: the play screen (the menu bar's window active)"),   # extension D6f
          ("PDOS_AS_AMENU", "A canvas: the menu loop with the DOS drop-downs"),
          ("PDOS_AS_AMSG", "A canvas: a re-skinned message box on top"),
          ("PDOS_AS_ANONE", "A canvas: none of these"),
          ("PDOS_AS_REPORT", "an O14 report of the DOS report renderer"),   # extension D7a (pdos_scn_report.h)
          ("PDOS_AS_REPORT_INFO", "Intelligence's wait for INFO"),   # extension D7b (pdos_report_info_wait)
          ("PDOS_AS_PALACE", "the DOS palace (improvement, view)"),          # extension D7j (pdos_scn_palace.h)
          ("PDOS_AS_CITY", "the DOS city screen"),                  # extension D7d (pdos_scn_city.h)
          ("PDOS_AS_SPACE", "the DOS spaceship screen"),                     # extension D7l (pdos_scn_space.h)
          ("PDOS_AS_RLIST", "a DOS list, production, buy or unit stack box"),   # extension D7f (pdos_rdlg.h)
          ("PDOS_AS_PEDIA", "the DOS Civilopedia (index, entry page)"),      # extension D7h (pdos_scn_pedia.h)
          ("PDOS_AS_NOTE", "a DOS instant advice or error note")]               # extension D7g2 (pdos_rdlg.h)
# extension D6f: the frame-2 scenes (the A canvas; PDOS_AS_RMENU is on both canvases)
A_SCENES = {"PDOS_AS_PLAY", "PDOS_AS_AMENU", "PDOS_AS_AMSG", "PDOS_AS_ANONE"}
# extension D7b: the frame-1 scenes whose passed presses take class P (PollMouseClick's own point, C.14.2)
P_SCENES = {"PDOS_AS_REPORT_INFO"}
# extension D7j: the frame-1 scenes whose passed press may be class W (WaitForKeyOrClick's own logical point in the
# scene's window, pdos_adapt.c's decide: the palace's selection waits read it, I-palace/press)
W_SCENES = {"PDOS_AS_PALACE"}
SCENE_ALIAS = {"PDOS_AS_INTRO": ["PDOS_AS_PAN", "PDOS_AS_LATE", "PDOS_AS_DISSOLVE"],
               "PDOS_AS_SETUP": ["PDOS_AS_SETUP0", "PDOS_AS_SETUP1", "PDOS_AS_SETUP2"]}
CORES = [("PDOS_AC_INTRO", "in its intro"),
         ("PDOS_AC_READY", "MenuZ ready (I-text: its EDIT focused; I-custom: dialog 143 open)"),
         ("PDOS_AC_WAIT", "MenuZ not ready"),
         # extension D7g: the science advisor's recommendation (outside PDOS_AC_ANY)
         ("PDOS_AC_ADVICE", "the science advisor's recommendation before the presentation's dismissal")]
CORE_ALIAS = {"PDOS_AC_ANY": ["PDOS_AC_INTRO", "PDOS_AC_READY", "PDOS_AC_WAIT"]}
DECISIONS = {"PDOS_DEC_PASS": "pass", "PDOS_DEC_CONSUME": "consume",
             "PDOS_DEC_MAP": "translate 1:1 (Return for Space, press and release)",
             "PDOS_DEC_STEPS": "translate", "PDOS_DEC_DRAG": "drag (consumed; the release decides)",
             # extension D7d: the DOS city screen's decision (pdos_city_key, pdos_city_press)
             "PDOS_DEC_CITY": "the DOS city screen decides (a character, a class-W click, Escape or nothing, the "
                              "release consumed; a key both city screens leave on passed with its release)",
             # extension D7f: the DOS box of pdos_rdlg.h decides (pdos_rdlg_key, pdos_rdlg_press, pdos_rdlg_choose)
             "PDOS_DEC_RLIST": "the DOS box decides (its bar or page, consumed; a chosen list item: the keys and "
                               "clicks that select it in the core's list, then Return or HELP; the buy question's "
                               "MenuZ item: its click, then Return; a stack row: its click (one unit: then Return); "
                               "-1: the dialog's own cancel, Escape; a press: consumed, the release decides)",
             # extension D7h: the DOS Civilopedia decides (pdos_pedia_decide)
             "PDOS_DEC_PEDIA": "the DOS Civilopedia decides (an index entry: the keys and clicks that select the "
                               "core's list item of the same entry, then Return; MORE: its own next page, consumed; "
                               "EXIT: the list dialog's own cancel, Escape; a page: Return, or a terrain's page B, "
                               "consumed; the release consumed)",
             # FB-134: the press's character alone (pdos_adapt.c decide)
             "PDOS_DEC_CHAR": "the character alone (a character message, no key press; its repeats and release "
                              "consumed)"}
VIEWS = {"PDOS_AV_NONE": "-", "PDOS_AV_KEY": "a DOS key", "PDOS_AV_SHORTCUT": "the shortcut letter as the DOS key",
         "PDOS_AV_STEP": "the box's own row up or down", "PDOS_AV_ROW": "the box's own row to item k",
         "PDOS_AV_HIGHLIGHT": "the box's own row to the row under the pointer",
         "PDOS_AV_CUSTOM": "the next Customize question"}                               # extension D5e
I5 = {"PDOS_I5_NONE": "-", "PDOS_I5_X": "position irrelevant (the movie window; D5d: dialog 151's)",
      "PDOS_I5_C": "control rectangle", "PDOS_I5_P": "ceil(16L/10), signed",
      "PDOS_I5_W": "ceil(16L/10), unsigned", "PDOS_I5_S": "floor(1.6L)",
      "PDOS_I5_A": "virtual-screen point (A canvas; a drop-down's row: its Windows item)"}   # extension D6f
PREDS = {"PDOS_PR_NONE": "at once", "PDOS_PR_MZ_READY": "when the {arg} MenuZ is ready",
         "PDOS_PR_MZ_SEL": "when MenuZ's selection is k", "PDOS_PR_DLG_OPEN": "when dialog {arg} is open",
         "PDOS_PR_EDIT_FOCUS": "when the EDIT control has the focus", "PDOS_PR_CURSOR": "when the cursor is {arg}",
         "PDOS_PR_STACK_WOKEN": "when the unit stack's row k is drawn",
         # extension D7f: the active list dialog's list box (pdos_rdlg_pend_state)
         "PDOS_PR_LB_SEL": "when the list box's selection is k",
         "PDOS_PR_LB_DONE": "when the list box shows the last keys' and clicks' selection"}
# extension D5c: a setup MenuZ predicate's step (PdosStep.arg2) is always 0: PdosStepT has no second argument
MZ_KINDS = {"PDOS_MZ_TITLE": "title", "PDOS_MZ_SETUP": "setup (step 0)"}
ACTS = {"PDOS_A_OWN": ("the key itself", 1), "PDOS_A_RETURN": ("Return", 2),
        "PDOS_A_LETTER": ("item k's letter", 2), "PDOS_A_CLICK": ("a click on item k's control", 3),
        "PDOS_A_MOVIE": ("a click at the movie window", 3),
        "PDOS_A_BUTTON": ("a click on the setup dialog's Go Back button 102", 3),      # extension D5c
        "PDOS_A_SPACE": ("Space", 2), "PDOS_A_LEFT": ("Left", 2),                    # extension D5d
        "PDOS_A_REGION": ("a click on dialog 143's Region control 0x323 + k", 3),    # extension D5e
        "PDOS_A_CANCEL": ("a click on dialog 143's Cancel button 0x66", 3),
        "PDOS_A_CTRL": ("Ctrl+k as a complete pair (Ctrl down, k down and up, Ctrl up)", 4),       # extension D6f
        "PDOS_A_MENU": ("command k's menu path (its mnemonics, the first with Alt)", 8),
        "PDOS_A_WND": ("a click on window k's control (a button)", 3),
        # extension D6fS-b: Return or Space (a click on the highlighted row's item; an Options row's popup opened again
        # after it: Alt, two letters) and Escape (Alt down and up) on the deepest DOS drop-down
        "PDOS_A_DCHOOSE": ("the highlighted row of the deepest drop-down chosen (a click on its Windows item, an "
                           "Options row's popup opened again; no command: the menu ends)", 8),
        "PDOS_A_DEND": ("Alt down and up (the menu loop ends)", 2),
        # extension D7f: the list box toward item k (keys and clicks from its live state), dialog 140's HELP button,
        # the unit stack dialog's row k
        "PDOS_A_LBPICK": ("the keys and clicks that move the list box toward item k", 8),
        "PDOS_A_LBHELP": ("a click on dialog 140's HELP button", 3),
        "PDOS_A_STACKROW": ("a click on the unit stack dialog's row k", 3)}


class Fail(Exception):
    pass


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def strip_comments(text):
    out = []
    i = 0
    n = len(text)
    while i < n:
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
            out.append(" ")
        elif text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text[i] == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(text[i])
            i += 1
    return "".join(out)


def split_args(body):
    """top-level comma split of a macro's argument text"""
    args, depth, cur, i = [], 0, [], 0
    while i < len(body):
        c = body[i]
        if c == '"':
            j = i + 1
            while body[j] != '"':
                j += 2 if body[j] == "\\" else 1
            cur.append(body[i:j + 1])
            i = j + 1
            continue
        if c in "({":
            depth += 1
        elif c in ")}":
            depth -= 1
        if c == "," and depth == 0:
            args.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        i += 1
    if "".join(cur).strip():
        args.append("".join(cur).strip())
    return args


def c_string(arg):
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"', arg)
    rest = re.sub(r'"((?:[^"\\]|\\.)*)"', "", arg).strip()
    if not parts or rest:
        raise Fail("not a string literal: %s" % arg[:60])
    return "".join(p.replace('\\"', '"').replace("\\\\", "\\") for p in parts)


def names(expr):
    return [t.strip() for t in expr.replace("(", " ").replace(")", " ").split("|") if t.strip()]


def header_names():
    h = strip_comments(read(HDR))
    found = set(re.findall(r"\b(PDOS_(?:AS|AC|AA|DEC|AV|A|PR)_\w+)\b", h))
    found |= set(re.findall(r"\b(PDOS_I5_\w+)\b", read(os.path.join(PORT, "present", "dos", "pdos_mouse.h"))))
    return found


def parse():
    """(steps {name: [(pred, arg, [acts])]}, rows [dict]) from pdos_adapt_tab.c"""
    src = strip_comments(read(TAB))
    macros = {}
    for m in re.finditer(r"#define\s+(\w+)\s+([^\n]+)", src):
        macros[m.group(1)] = m.group(2).strip()
    steps = {}
    for m in re.finditer(r"static const PdosStepT (q_\w+)\[(\d+)\] = \{(.*?)\};", src, re.S):
        seq = []
        for s in re.finditer(r"\{(PDOS_PR_\w+),\s*([\w-]+),\s*(\d+),\s*\{([^}]*)\}\}", m.group(3)):
            acts = [a.strip() for a in s.group(4).split(",") if a.strip() and a.strip() != "0"]
            if len(acts) != int(s.group(3)):
                raise Fail("%s: a step says %s acts, lists %d" % (m.group(1), s.group(3), len(acts)))
            seq.append((s.group(1), s.group(2), acts))
        if m.group(1) == "q_none":
            seq = []                             # the rows without steps: one empty placeholder entry
        elif len(seq) != int(m.group(2)):
            raise Fail("%s: %d steps parsed, %s declared" % (m.group(1), len(seq), m.group(2)))
        steps[m.group(1)] = seq
    i = src.index("pdos_adapt_rows[] = {")
    body = src[i:src.index("};", i)]
    rows = []
    pos = 0
    while True:
        j = body.find("ROW(", pos)
        if j < 0:
            break
        k = j + 4
        depth = 1
        while depth:
            c = body[k]
            if c == '"':
                k += 1
                while body[k] != '"':
                    k += 2 if body[k] == "\\" else 1
            elif c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
            k += 1
        a = split_args(body[j + 4:k - 1])
        if len(a) != 12:
            raise Fail("ROW with %d arguments: %s" % (len(a), body[j:j + 60]))

        def expand(e):
            out = []
            for t in names(e):
                out += names(macros[t]) if t in macros else [t]
            return out
        rows.append({"id": c_string(a[0]), "scene": expand(a[1]), "core": expand(a[2]), "action": expand(a[3]),
                     "decision": a[4], "view": a[5], "i5": a[6], "q": a[7], "dos": c_string(a[8]),
                     "win": c_string(a[9]), "ev": c_string(a[10]), "rec": c_string(a[11])})
        pos = k
    return steps, rows


def scene_text(r):
    sc = []
    for t in r["scene"]:
        sc += SCENE_ALIAS.get(t, [t])
    co = []
    for t in r["core"]:
        co += CORE_ALIAS.get(t, [t])
    s = " or ".join(d for n, d in SCENES if n in sc)
    if sorted(set(co)) == sorted(CORE_ALIAS["PDOS_AC_ANY"]):   # extension D7g: ANY, not every core state
        return s
    return "%s; core %s" % (s, " or ".join(d for n, d in CORES if n in co))


def steps_text(seq):
    out = []
    for pred, arg, acts in seq:
        when = PREDS[pred].format(arg=MZ_KINDS.get(arg, arg))
        out.append("%s: %s" % (when, ", ".join(ACTS[a][0] for a in acts)))
    return "; ".join(out)


def decision_text(r, steps):
    d = DECISIONS[r["decision"]]
    if r["decision"] == "PDOS_DEC_STEPS":
        return "%s: %s" % (d, steps_text(steps[r["q"]]))
    return d


def render(steps, rows):
    lines = [
        BEGIN,
        "### 1.7.2 Adapter table, version 2 (generated)",
        "",
        "Generated from `present/dos/pdos_adapt_tab.c` by `gen/dos/adapters.py`; do not edit by hand",
        "(`adapters.py check` in test.cmd: ADAPT_OK). Version 2 of the adapter table",
        "(`docs/verify/ext-d1-draft-C.md` C.12.4): the rows the DOS profile's filter stage executes",
        "(extension D4c1: I-intro, I-title, I-birth, and I-none for the N scenes without a row yet;",
        "extension D5b: I-menu's rows for a core MenuZ's re-skinned menu box, class R; extension D5c:",
        "I-setup's rows for the DOS setup pages, the difficulty page also in T4 before the core leaves its",
        "Birth; extension D5d: I-text's rows for the DOS name pages, I-wait's for dialog 151's introduction",
        "text; extension D5e: I-custom's rows for the DOS Customize World questions, I-wait's for its help",
        "screen; extension D6f: the A canvas's rows, I-play's on the play screen, I-menubar's while the",
        "menu loop shows the DOS drop-downs, I-menu's on a re-skinned box on top of the A canvas, its",
        "message boxes' and dialog 145's help, I-pass's elsewhere; extension D7a: I-report's rows for the",
        "O14 reports the DOS report renderer draws; extension D7b: I-report/info's while Intelligence waits",
        "for INFO, its presses at the DOS point by class P; extension D7j: I-palace's rows for the DOS palace,",
        "its selection waits as \"MenuZ ready\", a choice's drawing and the reveal as \"in its intro\" and its",
        "any-key waits as \"MenuZ not ready\", a passed selection press at WaitForKeyOrClick's own point, class",
        "W; extension D7d: I-city's while the DOS city screen shows, which decides each key and",
        "press as R:0D12:4A4E..5CCF does, its clicks by class W; extension D7l: I-space's rows for the DOS",
        "spaceship screen, the core's wait for a key or a click as \"MenuZ ready\", DOS's launch actions a",
        "click on the core's Launch button and every other key or button a click in the spaceship window;",
        "extension D7l2: I-wait's for the spaceship arrival, its presses at its window or the palace window;",
        "extension D7f: I-menu's list rows for the DOS boxes of the production list (dialog 140), Find City's",
        "list (dialog 131), the buy question (dialog 136) and the unit stack popup (dialog 141, I-stack), the",
        "core's dialog active as \"MenuZ ready\" (the buy question: its MenuZ in its input loop), each key and",
        "press decided by the DOS box; dialog 137's city name entry takes I-text's rows, its EDIT focused;",
        "extension D7g: I-menu/advice while the science advisor's recommendation waits for the dismissal the",
        "presentation gives it, as DOS's box does not wait;",
        "extension D7h: I-pedia's rows for the DOS Civilopedia, over every other N scene, the index's list",
        "dialog active as \"MenuZ ready\", an entry page's wait as \"in its intro\", each key and press decided",
        "by the DOS Civilopedia in DOS's mouse mode). The",
        "first row whose scene, core state and DOS-form action match a user action on the N canvas",
        "(frame 1), or since D6f on the A canvas (frame 2), decides it at the sync's instant; its repeats,",
        "moves and release follow that decision on every frame (the pairing rule, C.12.2), so every posted",
        "press has a posted release; a drag's release on another frame than its press's (the map layer's,",
        "C.15.4 case 13) is outside every DOS row. Moves on the N canvas are never posted; moves on the A",
        "canvas are posted, inside a DOS drop-down at the Windows item of the row under them (I5 class A).",
        "k is the item the action names: the shortcut's title item (N 0, L 1, E 2, C 3), the hotkey's",
        "item, the box's row for Return and Space, the row under a release. A step after one that waits",
        "goes to the pending translations (I4, C.13); a translation that cannot be kept or resolved",
        "consumes the whole action (C.13.4). The core's \"MenuZ ready\" is the title MenuZ's input loop",
        "in the I-title and I-intro rows, the box's own MenuZ's in the I-menu rows and the setup MenuZ's at the",
        "page's step in the I-setup rows (\"not ready\": before that loop, or elsewhere; \"in its intro\" in",
        "the I-setup rows: still in its Birth, T4). On a setup page k is the core's item of the row (the tribe",
        "page's row k is item k + 1, its added Custom. row item 0); \"MenuZ ready\" in the I-text rows is the",
        "core's text page at the page's step with its EDIT control focused, and in the I-custom rows dialog",
        "143 open with no help dialog; there k is the Region control 0x323 + k of dialog 143 (4q + i for item",
        "i of question q, 4q + 3 the question's help region). In I-play's rows k is the key of Ctrl+k",
        "('1'..'9', '0' for F1..F10), the command (109, 115) or the title group (1: File) of a menu path; in",
        "I-menu's help and message-box rows the window of the button clicked, in I-space's rows the Launch",
        "button or the spaceship window. Rows I-wait's other scenes, I-menu's other boxes and those of D6",
        "and D7 are still the proposals of 1.7. Windows-only keys and clicks that",
        "pass (I3, C.12.9)",
        "are named in the last column. No adapter uses a Ctrl+Shift combination or Alt+Enter, so no",
        "produced or passed input forms a host chord (A3).",
        "",
        "| Row | Scene condition | DOS-form action | Decision | Windows-form events | View action | I5 class "
        "| Evidence | Recorded |",
        "|---|---|---|---|---|---|---|---|---|",
    ]
    for r in rows:
        cells = [r["id"], scene_text(r), r["dos"], decision_text(r, steps), r["win"], VIEWS[r["view"]],
                 I5[r["i5"]], r["ev"], r["rec"]]
        lines.append("| " + " | ".join(cells) + " |")
    lines.append(END)
    return lines


def adapters_named():
    doc = read(DOC)
    sec = doc[doc.index("### 0.3 Adapters"):doc.index("### 0.4 ")]
    return set(re.findall(r"\bI-[a-z]+\b", sec))


def validate(steps, rows, errors):
    known = header_names()
    seen = set()
    named = adapters_named()
    for r in rows:
        w = r["id"]
        if w in seen:
            errors.append("%s: the id repeats" % w)
        seen.add(w)
        if w.split("/")[0] not in named:
            errors.append("%s: adapter %s is not named in DOS-PROFILE.md 0.3" % (w, w.split("/")[0]))
        for t in r["scene"] + r["core"] + r["action"] + [r["decision"], r["view"], r["i5"]]:
            if t not in known and t not in SCENE_ALIAS and t not in CORE_ALIAS:
                errors.append("%s: unknown constant %s" % (w, t))
        for t, table in ((r["decision"], DECISIONS), (r["view"], VIEWS), (r["i5"], I5)):
            if t not in table:
                errors.append("%s: %s has no text" % (w, t))
        if r["q"] not in steps:
            errors.append("%s: unknown step sequence %s" % (w, r["q"]))
            continue
        seq = steps[r["q"]]
        if (r["decision"] == "PDOS_DEC_STEPS") != bool(seq):
            errors.append("%s: decision %s with %d steps" % (w, r["decision"], len(seq)))
        if len(seq) > 6:
            errors.append("%s: %d steps (PDOS_PEND_STEPS 6)" % (w, len(seq)))
        for i, (pred, arg, acts) in enumerate(seq):
            if pred not in PREDS:
                errors.append("%s: unknown predicate %s" % (w, pred))
            if len(acts) > 4:
                errors.append("%s: step %d has %d acts (PDOS_STEP_ACTS 4)" % (w, i, len(acts)))
            if sum(ACTS[a][1] for a in acts if a in ACTS) > 8:
                errors.append("%s: step %d over PDOS_PEND_EVENTS 8 events" % (w, i))
            for a in acts:
                if a not in ACTS:
                    errors.append("%s: unknown act %s" % (w, a))
                if a == "PDOS_A_OWN" and (i != 0 or pred != "PDOS_PR_NONE"):
                    errors.append("%s: the user's own press outside the first, immediate step" % w)
        presses = {"PDOS_AA_LPRESS", "PDOS_AA_RPRESS", "PDOS_AA_ONBAR"} & set(r["action"])
        a_rows = set(r["scene"]) <= A_SCENES
        if presses and r["decision"] == "PDOS_DEC_PASS":
            if a_rows and r["i5"] != "PDOS_I5_A":
                errors.append("%s: a passed frame-2 press without class A (extension D6f)" % w)
            elif (not a_rows and r["i5"] != "PDOS_I5_X" and
                  not (set(r["scene"]) <= P_SCENES and r["i5"] == "PDOS_I5_P") and        # extension D7b
                  not (set(r["scene"]) <= W_SCENES and r["i5"] == "PDOS_I5_W")):          # extension D7j
                errors.append("%s: a passed press without class X (a frame-1 point needs its class, C.14.1; "
                              "extension D7b: class P only in %s; extension D7j: class W only in %s)"
                              % (w, ", ".join(sorted(P_SCENES)), ", ".join(sorted(W_SCENES))))
        if r["i5"] == "PDOS_I5_A" and not a_rows:
            errors.append("%s: class A outside the frame-2 scenes (extension D6f)" % w)
        # extension D7d: the city screen's clicks are CityScreenWndProc's points (C.14.2 class W)
        if presses and r["decision"] == "PDOS_DEC_CITY" and r["i5"] != "PDOS_I5_W":
            errors.append("%s: a city screen press without class W (extension D7d)" % w)


def doc_section():
    doc = read(DOC)
    if BEGIN not in doc or END not in doc:
        return None
    return doc[doc.index(BEGIN):doc.index(END) + len(END)].split("\n")


def main(argv):
    mode = argv[1] if len(argv) > 1 else "check"
    errors = []
    try:
        steps, rows = parse()
    except (Fail, ValueError, KeyError, IndexError) as e:
        print("ADAPT %s" % e)
        print("ADAPT_FAILED=1")
        return 1
    validate(steps, rows, errors)
    for r in rows:
        for c in (r["dos"], r["win"], r["ev"], r["rec"], r["id"]):
            if "|" in c:
                errors.append("%s: a cell holds '|'" % r["id"])
    gen = render(steps, rows)
    for k, l in enumerate(gen):
        if ADDR.search(l):
            errors.append("generated line %d names a Windows address %s" % (k + 1, ADDR.search(l).group(0)))
    if mode == "print":
        print("\n".join(gen))
        return 0
    if mode == "gen":
        if errors:
            for e in errors:
                print("ADAPT " + e)
            print("ADAPT_FAILED=%d" % len(errors))
            return 1
        with open(DOC, encoding="utf-8", newline="") as f:
            doc = f.read()
        nl = "\r\n" if "\r\n" in doc else "\n"
        text = nl.join(gen)
        if BEGIN in doc and END in doc:
            doc = doc[:doc.index(BEGIN)] + text + doc[doc.index(END) + len(END):]
        else:
            doc = doc.replace(ANCHOR, text + nl + nl + ANCHOR, 1)
        with open(DOC, "w", encoding="utf-8", newline="") as f:
            f.write(doc)
        print("ADAPT_GEN rows %d" % len(rows))
        return 0
    have = doc_section()
    if have is None:
        errors.append("DOS-PROFILE.md has no generated section 1.7.2 (run adapters.py gen)")
    else:
        have = [l.rstrip("\r") for l in have]
        if have != gen:
            for k in range(max(len(have), len(gen))):
                a = have[k] if k < len(have) else "<missing>"
                b = gen[k] if k < len(gen) else "<missing>"
                if a != b:
                    errors.append("DOS-PROFILE.md 1.7.2 line %d differs from pdos_adapt_tab.c:\n  doc: %s\n  gen: %s" %
                                  (k + 1, a[:160], b[:160]))
                    break
    for e in errors:
        print("ADAPT " + e)
    if errors:
        print("ADAPT_FAILED=%d" % len(errors))
        return 1
    print("ADAPT_OK rows %d steps %d" % (len(rows), sum(len(s) for s in steps.values())))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
