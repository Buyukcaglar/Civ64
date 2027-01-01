"""obs_lint.py - the observer's static check (extension D3a; ext-d1-draft-A.md 6.2, O3/O4).

    C:/Python314/python -B claude/port/tests/harness/obs_lint.py     OBS_LINT_OK or OBS_LINT_FAILED=n

Read only.  Over present/**/*.c and present/**/*.h (comments, string and character literals
removed; the two `#include "w16_obs.h"` / `#include "w16_int.h"` lines exempt, since the observer's
types and queries are declared there) it fails on:
  - any identifier w16_<x> that is not w16q_<x> (every w16 API and internal);
  - VM_SITE, VM_API_, fr_enter, fr_leave, vm_step, vm_steps, vm_site;
  - mem_rd, mem_wr, RD_ACC, WR_ACC, acc_chk;
  - host_poll_event, w16_queue, post_event;
  - g_randSeed, 0x14204EE0;
  - an assignment to a cpu register (cpu.<reg> =);
  - a cast that drops const from a w16q_ result ((T *)w16q_...( with T not const).
Area C's rules (C.15.5, C.21 A-6) over present/dos/pdos_*.c and present/input.c: no w16_ other than
w16q_, no g_randSeed or 1420:4EE0, no call or declaration of RandomBelow( (the probe-row name
OBS_P_RandomBelow is allowed), no post_event or host_poll_event, no vm_ symbol, no #if CIV_CHECKED.
Extension D4c1 adds area C's headers present/dos/pdos_*.h to those rules, and I1's rule (C.12.1):
a host event type HOST_EV_<x> appears in present/dos/pdos_*.[ch] code only in the filter stage
(pdos_adapt.c, pdos_adapt.h) and in pdos_seq.c's pdos_seq_autocontinue_release (the user's one
exception, D4b4), so no other DOS module produces input; extension D7g: also in pdos_reskin.c's
pdos_r_advice_post (the science advisor's recommendation's dismissal, the orchestrator's ruling of
2026-10-17 15:46).

It also checks:
  - every OBS_PROBES[] row of present/obs_tables.c against core/gen/civ_frames.c (a FrameDesc of
    that name at that address with that far_ret), rows sorted, no duplicate (the full regeneration
    against the inventory and the listings is gen/obs_tables.py --check, also run by test.cmd);
  - every OBS_CALLSITES[] row names a key and is sorted;
  - the DESIGN.md and TRACE.md "observer probe" rows, once those tables exist (a line starting
    "| observer probe |"): each names a key with its phases;
  - exit phases (RV2-1): every OBS_AT_EXIT(OBS_P_<name>) marker in present/ names a key with the X
    phase; area B's initialiser tables are read too (extension D4a): the ROW(...) rows of
    present/dos/pdos_scene_tab.c (141 rows, consecutive; an exit-0 row's entry key needs the X phase,
    an exit key the phase its exit_at names) and every positional `PdosMacro name[] = {{OBS_P_x, ra,
    ...}, ...}` initialiser (the key needs the X phase), with each (key, ra) a row of OBS_CALLSITES[];
  - call-site rows (RV2-4): obs_callsite(...) calls in present/ with constant arguments (hex
    literals or OBS_PROBES[OBS_P_<name>].addr) name a row of OBS_CALLSITES[];
  - every w16_target_done( and w16_screen_dirty( call in platform/w16 lies in a function that emits
    OBS_DRAW (W16_OBS_DRAW, W16_OBS_DRAW_WND or a helper or macro of the same file that does), or is
    one of the two funnels (w16_target_done, w16_screen_dirty);
  - w16_obs.c calls only the reviewed read-only getters and its own functions (draft A 5.2, A7);
  - w16q_draw_on's call graph reaches neither funnel, once it exists (extension M).
"""
from __future__ import annotations

import glob
import os
import re
import sys

PORT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PRESENT = os.path.join(PORT, "present")
W16 = os.path.join(PORT, "platform", "w16")
FRAMES = os.path.join(PORT, "core", "gen", "civ_frames.c")
TABLES = os.path.join(PRESENT, "obs_tables.c")
DESIGN = os.path.join(PORT, "docs", "DESIGN.md")
TRACE = os.path.join(PORT, "docs", "TRACE.md")

# the read-only getters w16_obs.c may call (reviewed for D3a: none faults, none has a side effect
# beyond w16_obs.c's own diagnostics; ext-D3-probe-verification.md "w16q_* queries")
REVIEWED_CALLS = {
    # w16 getters and accessors
    "w16_dc", "w16_obj", "w16_obj_kind", "w16_screen", "w16_system_rgb", "w16_clock_us",
    "w16_wnd_info", "w16_wnd_vis", "w16_wnd_desktop", "w16_wnd_first_child", "w16_wnd_next",
    "w16_wnd_active", "w16_wnd_focus", "w16_wnd_capture", "w16_wnd_client_vis_obs", "w16_btn_info",
    "w16_edit_info", "w16_lb_info", "w16_lb_text", "w16_menu_track_info", "w16_cursor_info",
    "w16_current_cursor", "w16_font_face_of", "w16_font_height", "w16_font_ascent",
    "w16_font_res_id", "w16_font_lf", "w16_queue_input_count", "w16_palette_map",
    "w16_palette_realized",
    # extension M (ext-d1-draft-D.md 17 A-3): the outline's state and the DC-free rasterisers on a
    # caller surface (none reaches a damage funnel: check_draw_on), the colour mapping
    "w16_sys_track_info", "w16_color_phys", "w16_paint_brush", "w16_rast_fill", "w16_rast_frame",
    "w16_rast_line", "w16_text_draw", "w16_text_box", "w16_font_face_of", "w16_rect_empty",
    "w16_rect_intersect",
    # extension D5b (draft A 5.2, A-B3): the open #MsgBox's record, copied (user_msgbox.c; read only,
    # allocates nothing)
    "w16_msgbox_info",
    # extension D6f (draft A 5.1, 5.2: w16q_menu_item, w16q_menu_bar): user_menu.c's item getters (find_item
    # and M() read the menu table only), user_wnd.c's menu_display wrapper (pure) and menu-bar rectangles
    # (nc_parts and menu_bar_rects compute; nothing is drawn or allocated), user_menutrack.c's open popup's item
    # rectangle (reads g_obs_mt, as w16_menu_track_info)
    "w16_menu_count", "w16_menu_item_text", "w16_menu_item_flags", "w16_menu_item_id", "w16_menu_display",
    "w16_wnd_menu_bar", "w16_menu_track_item",
    # extension D6fS-a (w16q_wnd_vis_skip, w16q_wnd_client_vis_skip, w16q_upd_pending, w16q_menu_saved;
    # ext-D6fS-a-record.md): user_wnd.c's visible region without the popups' overlays and the skipped windows
    # (vis_region's walk on the caller's W16Rgn; reads the window records only, allocates nothing) and the update
    # regions meeting a rectangle (paint_walk's test, read only), user_menutrack.c's saved pixels of an open popup
    # level (reads g_obs_mt, as w16_menu_track_info)
    "w16_wnd_vis_skip", "w16_wnd_upd_pending", "w16_menu_track_saved",
    # extension SNES-05 (w16q_lb_item_h): user_listbox.c's row height of a list (item_h: the font's height, read
    # only, allocates nothing)
    "w16_lb_item_h",
    # MODERN-30 (w16q_wnd_word, w16q_cursor_pos; reviewed 2026-11-07 for MODERN-40's final Asan pass):
    # user_wnd.c's GetWindowWord (W() lookup, NULL for an unknown handle -> 0; off >= 0 bounds-checked against
    # cb_extra; reads the record only, allocates nothing) and queue.c's last pointer position (copies g_cur_x/y)
    "w16_GetWindowWord", "w16_queue_cursor",
    # vm read-only helpers and the probe table
    "vm_seg", "vm_handle_to_sel", "vm_probe_install", "vm_fault", "fp_add", "hp_add", "vm_s16",
    # region helpers on the caller's own W16Rgn (w16_int.h)
    "rgn_clear",
    # the observer's own channel (present/observe.c)
    "obs_event", "obs_probe", "obs_tick",
    # C library
    "memset", "memcpy", "memcmp", "strlen", "sizeof",
}

FORBIDDEN_PRESENT = [
    (re.compile(r"\bw16_[A-Za-z]"), "w16_ identifier (only w16q_ queries)"),
    (re.compile(r"\bVM_SITE\b"), "VM_SITE"),
    (re.compile(r"\bVM_API_"), "VM_API_"),
    (re.compile(r"\bfr_enter\b"), "fr_enter"),
    (re.compile(r"\bfr_leave\b"), "fr_leave"),
    (re.compile(r"\bvm_step\b"), "vm_step"),
    (re.compile(r"\bvm_steps\b"), "vm_steps"),
    (re.compile(r"\bvm_site\b"), "vm_site"),
    (re.compile(r"\bmem_rd"), "mem_rd"),
    (re.compile(r"\bmem_wr"), "mem_wr"),
    (re.compile(r"\bRD_ACC"), "RD_ACC"),
    (re.compile(r"\bWR_ACC"), "WR_ACC"),
    (re.compile(r"\bacc_chk\b"), "acc_chk"),
    (re.compile(r"\bhost_poll_event\b"), "host_poll_event"),
    (re.compile(r"\bpost_event\b"), "post_event"),
    (re.compile(r"\bg_randSeed\b"), "g_randSeed"),
    (re.compile(r"0x14204EE0", re.I), "0x14204EE0"),
    (re.compile(r"\bcpu\s*\.\s*[A-Za-z_]\w*\s*(?:\[[^\]]*\]\s*)?(?:=(?!=)|\+=|-=|\|=|&=|\^=|<<=|>>=|\+\+|--)"),
     "cpu register assignment"),
    (re.compile(r"--\s*cpu\s*\.|\+\+\s*cpu\s*\."), "cpu register assignment"),
    (re.compile(r"\(\s*(?!const\b)(?:unsigned\s+|signed\s+)?[A-Za-z_]\w*\s*\*+\s*\)\s*w16q_\w+\s*\("),
     "cast dropping const from a w16q_ result"),
]

FORBIDDEN_AREA_C = [
    (re.compile(r"\bw16_[A-Za-z]"), "w16_ identifier (area C)"),
    (re.compile(r"\bg_randSeed\b"), "g_randSeed (area C)"),
    (re.compile(r"1420:4EE0", re.I), "1420:4EE0 (area C)"),
    (re.compile(r"(?<![\w.])RandomBelow\s*\("), "RandomBelow( (area C)"),
    (re.compile(r"\bpost_event\b"), "post_event (area C)"),
    (re.compile(r"\bhost_poll_event\b"), "host_poll_event (area C)"),
    (re.compile(r"\bvm_\w"), "vm_ symbol (area C)"),
]
AREA_C_IF_CHECKED = re.compile(r"^\s*#\s*(?:if|ifdef|elif)\b[^\n]*\bCIV_CHECKED\b", re.M)

INCLUDE_EXEMPT = re.compile(r'^\s*#\s*include\s+"(?:w16_obs\.h|w16_int\.h)"\s*$')

# I1 (extension D4c1): the DOS modules that may name a host event type: None anywhere in the file,
# else only inside the named function
HOST_EV = re.compile(r"\bHOST_EV_\w+")
I1_FILES = {"pdos_adapt.c": None, "pdos_adapt.h": None, "pdos_seq.c": "pdos_seq_autocontinue_release",
            "pdos_reskin.c": "pdos_r_advice_post"}     # extension D7g: the recommendation's dismissal


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def strip_code(text):
    """C text with comments, string and character literals replaced by spaces (newlines kept)."""
    out = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        elif c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(c + " " * max(0, j - i - 2) + (c if j - i >= 2 else ""))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def present_files():
    files = []
    for ext in ("*.c", "*.h"):
        files += glob.glob(os.path.join(PRESENT, "**", ext), recursive=True)
    return sorted(set(files))


def rel(path):
    return os.path.relpath(path, PORT).replace("\\", "/")


def scan(path, rules, errors, exempt_includes=True):
    code = strip_code(read(path))
    for ln, line in enumerate(code.split("\n"), 1):
        if exempt_includes and INCLUDE_EXEMPT.match(line):
            continue
        if re.match(r"^\s*#\s*include\b", line) and not exempt_includes:
            pass
        for rx, what in rules:
            if rx.search(line):
                errors.append("%s:%d: %s" % (rel(path), ln, what))


def a2i(a):
    s, o = a.split(":")
    return (int(s, 16) << 16) | int(o, 16)


def load_frames():
    """name -> (address, far_ret) of every FrameDesc in civ_frames.c"""
    text = read(FRAMES)
    out = {}
    for m in re.finditer(r"const\s+FrameDesc\s+FR_(\w+)\s*=\s*\{([^;]*)\};", text):
        body = m.group(2)
        am = re.search(r"0x([0-9A-Fa-f]{8})u?", body)
        out[m.group(1)] = (int(am.group(1), 16) if am else None, body)
    return out


def load_tables():
    text = read(TABLES)
    probes = [(int(m.group(1), 16), m.group(2), m.group(3), int(m.group(4)))
              for m in re.finditer(r'\{0x([0-9A-F]{8})u, "(\w+)", (EN \| EX|EN|EX), (\d)u\}', text)]
    sites = [(int(m.group(1), 16), int(m.group(2), 16), int(m.group(3)), m.group(4))
             for m in re.finditer(r'\{0x([0-9A-F]{8})u, 0x([0-9A-F]{8})u, (\d)u, "([^"]+)"\}', text)]
    return probes, sites


def check_tables(errors):
    probes, sites = load_tables()
    frames = load_frames()
    if not probes:
        errors.append("present/obs_tables.c: no OBS_PROBES rows found")
        return {}, set()
    addrs = [p[0] for p in probes]
    if addrs != sorted(addrs) or len(set(addrs)) != len(addrs):
        errors.append("present/obs_tables.c: OBS_PROBES not sorted by address or has duplicates")
    keys = {}
    for addr, name, ph, far in probes:
        phases = (1 if "EN" in ph else 0) | (2 if "EX" in ph else 0)
        keys[addr] = (name, phases)
        fd = frames.get(name)
        if fd is None:
            errors.append("probe %04X:%04X %s: no FrameDesc FR_%s" % (addr >> 16, addr & 0xFFFF, name, name))
            continue
        if fd[0] != addr:
            errors.append("probe %04X:%04X %s: FrameDesc address differs" % (addr >> 16, addr & 0xFFFF, name))
        # positional: addr, name, argbytes, popbytes, kind, far_ret, ... (vm.h FrameDesc)
        fields = [f.strip() for f in fd[1].split(",")]
        if len(fields) < 6 or fields[4] == "FR_JUMP":
            errors.append("probe %04X:%04X %s: FrameDesc is not a frame" % (addr >> 16, addr & 0xFFFF, name))
        elif int(fields[5].rstrip("uU")) != far:
            errors.append("probe %04X:%04X %s: far_ret differs from its FrameDesc" % (addr >> 16, addr & 0xFFFF, name))
    keyset = set(keys)
    order = [(s[0], s[1]) for s in sites]
    if order != sorted(order):
        errors.append("present/obs_tables.c: OBS_CALLSITES not sorted by callee, then ra")
    for callee, ra, far, label in sites:
        if callee not in keyset:
            errors.append("call site %s: callee is not a key" % label)
    return keys, set((s[0], s[1], s[2]) for s in sites)


def check_doc_rows(keys, errors):
    """the DESIGN.md / TRACE.md "observer probe" rows, once they exist"""
    for path in (DESIGN, TRACE):
        if not os.path.isfile(path):
            continue
        rows = [l for l in read(path).split("\n") if l.startswith("| observer probe |")]
        for l in rows:
            cells = [c.strip() for c in l.strip().strip("|").split("|")]
            m = re.search(r"\b([0-9A-F]{4}:[0-9A-F]{4})\b", l)
            if m is None or a2i(m.group(1)) not in keys:
                errors.append("%s: observer probe row names no key: %s" % (rel(path), l.strip()))
                continue
            name, phases = keys[a2i(m.group(1))]
            if name not in l:
                errors.append("%s: observer probe row %s does not name %s" % (rel(path), m.group(1), name))
            want = ("E" if phases & 1 else "") + ("X" if phases & 2 else "")
            if not any(c.replace(" ", "").replace(",", "").replace("|", "") == want for c in cells):
                errors.append("%s: observer probe row %s lacks its phases %s" % (rel(path), m.group(1), want))


def check_exit_phases(keys, errors):
    names = {v[0]: v[1] for v in keys.values()}
    for path in present_files():
        if os.path.basename(path) in ("observe.h", "obs_tables.h", "obs_tables.c"):
            continue
        code = strip_code(read(path))
        for m in re.finditer(r"\bOBS_AT_EXIT\s*\(\s*OBS_P_(\w+)\s*\)", code):
            ph = names.get(m.group(1))
            if ph is None:
                errors.append("%s: OBS_AT_EXIT names no key %s" % (rel(path), m.group(1)))
            elif not ph & 2:
                errors.append("%s: OBS_AT_EXIT(OBS_P_%s): the key has no exit phase" % (rel(path), m.group(1)))


def parse_u32(tok):
    """an unsigned literal (hex or 0) as an int, None for anything else"""
    tok = tok.strip()
    m = re.fullmatch(r"0[xX]([0-9A-Fa-f]+)[uUlL]*", tok)
    if m:
        return int(m.group(1), 16)
    if re.fullmatch(r"0[uU]?", tok):
        return 0
    return None


def split_top(body):
    """the top-level comma separated fields of body (braces and parentheses respected)"""
    out, depth, cur = [], 0, []
    for c in body:
        if c in "{(":
            depth += 1
        elif c in "})":
            depth -= 1
        if c == "," and depth == 0:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
    if "".join(cur).strip():
        out.append("".join(cur).strip())
    return out


def matching(code, start, open_c, close_c):
    """the index just past the bracket that closes the one opened before `start`, -1: none"""
    depth = 1
    i = start
    while i < len(code):
        if code[i] == open_c:
            depth += 1
        elif code[i] == close_c:
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return -1


def check_b_tables(keys, sites, errors):
    """Area B's initialiser tables (extension D4a; draft B 7.3, 9.1; RV2-1, RV2-4): the ROW(...) rows of
    pdos_scene_tab.c (PdosSceneRow: row, class, entry key, ra, exit key, exit ra, exit phase, ...) and the
    positional PdosMacro initialisers (key, ra, ...) anywhere in present/.  Keys are OBS_P_<name> constants
    of the probe table, ra values hex literals.  Checked: the key exists and has the phase the table needs
    (an exit-0 row or a macro needs the X phase), and every (key, ra) names an OBS_CALLSITES row."""
    info = {v[0]: (a, v[1]) for a, v in keys.items()}
    pairs = {(c, r) for c, r, f in sites}
    near = {(c, r & 0xFFFF) for c, r, f in sites if f == 0}

    def site_ok(addr, ra):
        return (addr, ra) in pairs or (addr, ra & 0xFFFF) in near

    for path in present_files():
        base = os.path.basename(path)
        if base in ("observe.h", "obs_tables.h", "obs_tables.c"):
            continue
        code = strip_code(read(path))
        if base == "pdos_scene_tab.c":
            nrows = 0
            for m in re.finditer(r"\bROW\s*\(", code):
                end = matching(code, m.end(), "(", ")")
                f = split_top(code[m.end():end - 1]) if end > 0 else []
                if len(f) != 12 or not f[0].isdigit():
                    continue                                  # the #define's parameter names
                nrows += 1
                n = int(f[0])
                where = "%s: row %d" % (rel(path), n)
                if n != nrows:
                    errors.append("%s: rows not consecutive (expected %d)" % (where, nrows))
                for label, tok, ra_tok, at_tok in (("entry", f[2], f[3], None), ("exit", f[4], f[5], f[6])):
                    if tok == "PDOS_NO_KEY":
                        if label == "exit" and (parse_u32(ra_tok) or at_tok != "0"):
                            errors.append("%s: exit without a key has a call site or phase" % where)
                        if label == "entry" and (parse_u32(ra_tok) or f[4] != "PDOS_NO_KEY"):
                            errors.append("%s: no entry key but a call site or an exit key" % where)
                        continue
                    km = re.fullmatch(r"OBS_P_(\w+)", tok)
                    if km is None or km.group(1) not in info:
                        errors.append("%s: %s key %s names no OBS_PROBES row" % (where, label, tok))
                        continue
                    addr, ph = info[km.group(1)]
                    ra = parse_u32(ra_tok)
                    if ra is None:
                        errors.append("%s: %s call site %s is not a literal" % (where, label, ra_tok))
                    elif ra and not site_ok(addr, ra):
                        errors.append("%s: %s (%s, 0x%08X) names no OBS_CALLSITES row" % (where, label, tok, ra))
                    if label == "entry":
                        if not ph & 1:
                            errors.append("%s: entry key %s has no entry phase" % (where, tok))
                        if f[4] == "PDOS_NO_KEY" and not ph & 2:
                            errors.append("%s: exit-0 row: entry key %s has no exit phase (RV2-1)" % (where, tok))
                    else:
                        want = {"PDOS_AT_ENTER": 1, "PDOS_AT_EXIT": 2}.get(at_tok)
                        if want is None or not ph & want:
                            errors.append("%s: exit key %s lacks the phase %s" % (where, tok, at_tok))
            if nrows != 141:
                errors.append("%s: %d rows, DOS-PROFILE.md 1.8 has 141" % (rel(path), nrows))
        for m in re.finditer(r"\bPdosMacro\s+\w+\s*\[[^\]]*\]\s*=\s*\{", code):
            end = matching(code, m.end(), "{", "}")
            body = code[m.end():end - 1] if end > 0 else ""
            for entry in split_top(body):
                if not entry.startswith("{"):
                    continue
                f = split_top(entry[1:entry.rfind("}")])
                where = "%s: PdosMacro %s" % (rel(path), f[0] if f else "?")
                km = re.fullmatch(r"OBS_P_(\w+)", f[0]) if f else None
                if km is None or km.group(1) not in info:
                    errors.append("%s: the key names no OBS_PROBES row" % where)
                    continue
                addr, ph = info[km.group(1)]
                if not ph & 2:
                    errors.append("%s: the key has no exit phase (RV2-1)" % where)
                ra = parse_u32(f[1]) if len(f) > 1 else None
                if ra is None:
                    errors.append("%s: the call site is not a literal" % where)
                elif ra and not site_ok(addr, ra):
                    errors.append("%s: (0x%08X) names no OBS_CALLSITES row (RV2-4)" % (where, ra))


def const_addr(arg, keys_by_name):
    arg = arg.strip()
    m = re.fullmatch(r"0x([0-9A-Fa-f]{1,8})u?l?", arg, re.I)
    if m:
        return int(m.group(1), 16)
    m = re.fullmatch(r"OBS_PROBES\s*\[\s*OBS_P_(\w+)\s*\]\s*\.\s*addr", arg)
    if m:
        return keys_by_name.get(m.group(1), -1)
    return None


def check_callsites(keys, sites, errors):
    keys_by_name = {v[0]: a for a, v in keys.items()}
    pairs = {(c, r) for c, r, f in sites}
    near = {(c, r & 0xFFFF) for c, r, f in sites if f == 0}
    for path in present_files():
        if os.path.basename(path) in ("observe.h", "observe.c"):
            continue
        code = strip_code(read(path))
        for m in re.finditer(r"\bobs_callsite\s*\(([^()]*)\)", code):
            args = m.group(1).split(",")
            if len(args) != 2:
                continue
            c = const_addr(args[0], keys_by_name)
            r = const_addr(args[1], keys_by_name)
            if c is None or r is None:
                continue
            if (c, r) not in pairs and (c, r & 0xFFFF) not in near:
                errors.append("%s: obs_callsite(%s) names no OBS_CALLSITES row" % (rel(path), m.group(1).strip()))


def functions(code):
    """[(name, body)] of the top-level function definitions of stripped C code"""
    out = []
    depth = 0
    i = 0
    n = len(code)
    start = 0
    while i < n:
        c = code[i]
        if c == "{":
            if depth == 0:
                head = code[start:i]
                m = re.search(r"(\w+)\s*\([^;{}]*\)\s*$", head)
                fname = m.group(1) if m else None
                body_start = i
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                if fname is not None:
                    out.append((fname, code[body_start:i + 1]))
                start = i + 1
        elif c == ";" and depth == 0:
            start = i + 1
        elif c == "#" and depth == 0 and (i == 0 or code[i - 1] == "\n"):
            j = i
            while True:
                k = code.find("\n", j)
                if k < 0:
                    k = n
                    break
                if code[k - 1] != "\\":
                    break
                j = k + 1
            start = k
            i = k
            continue
        i += 1
    return out


def macros(code):
    """name -> the bodies of all its definitions (both branches of an #if), joined"""
    out = {}
    for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+(\w+)\s*\([^)]*\)((?:[^\n]*\\\n)*[^\n]*)", code, re.M):
        out[m.group(1)] = out.get(m.group(1), "") + "\n" + m.group(2)
    return out


def check_funnels(errors):
    funnels = {"w16_target_done", "w16_screen_dirty"}
    for path in sorted(glob.glob(os.path.join(W16, "*.c"))):
        if os.path.basename(path) == "w16_obs.c":
            continue
        code = strip_code(read(path))
        fns = functions(code)
        defs = macros(code)
        emit = {"W16_OBS_DRAW", "W16_OBS_DRAW_WND"}
        changed = True
        while changed:
            changed = False
            for name, body in list(fns) + list(defs.items()):
                if name in emit:
                    continue
                if any(re.search(r"\b%s\b" % re.escape(e), body) for e in emit):
                    emit.add(name)
                    changed = True
        for name, body in fns:
            if name in funnels:
                continue
            if re.search(r"\b(?:w16_target_done|w16_screen_dirty)\s*\(", body) and name not in emit:
                errors.append("%s: %s calls a damage funnel and emits no OBS_DRAW" % (rel(path), name))


def check_w16_obs_calls(errors):
    path = os.path.join(W16, "w16_obs.c")
    code = strip_code(read(path))
    own = {name for name, _ in functions(code)}
    own |= set(macros(code))
    keywords = {"if", "for", "while", "switch", "return", "sizeof", "defined"}
    for ln, line in enumerate(code.split("\n"), 1):
        if re.match(r"^\s*#", line):
            continue
        for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", line):
            name = m.group(1)
            if name in keywords or name in own or name in REVIEWED_CALLS:
                continue
            if name.startswith(("W16_OBS_", "VM_", "W16_")) or name.isupper():
                continue                      # macros (their expansions are reviewed in w16_obs.h)
            if name.startswith(("w16q_", "w16_obs_")):
                continue
            # a declaration's or definition's own name, or a cast like (uint16_t)(x)
            if re.match(r"^\s*(?:static\s+)?(?:const\s+)?\w[\w\s\*]*\b%s\s*\(" % name, line) and \
                    not re.search(r"[=(,]\s*%s\s*\(" % name, line):
                continue
            if re.fullmatch(r"u?int\d+_t|size_t|char|int|unsigned|void|vptr_t", name):
                continue
            errors.append("platform/w16/w16_obs.c:%d: call of %s is not a reviewed getter" % (ln, name))


def check_draw_on(errors):
    path = os.path.join(W16, "w16_obs.c")
    code = strip_code(read(path))
    fns = dict(functions(code))
    if "w16q_draw_on" not in fns:
        return
    # the rasterisers it calls live in gdi_draw.c and gdi_font.c (extension M, A-3b): follow them
    for other in ("gdi_draw.c", "gdi_font.c"):
        for name, body in functions(strip_code(read(os.path.join(W16, other)))):
            fns.setdefault(name, body)
    seen = set()
    todo = ["w16q_draw_on"]
    while todo:
        f = todo.pop()
        if f in seen or f not in fns:
            continue
        seen.add(f)
        body = fns[f]
        if re.search(r"\b(?:w16_target_done|w16_screen_dirty)\s*\(", body):
            errors.append("w16q_draw_on reaches a damage funnel through %s" % f)
        todo += re.findall(r"\b(\w+)\s*\(", body)


def selftest(errors):
    """the rules on fixed samples: each forbidden form found, each allowed form passed"""
    bad = [
        "x = w16_GetDC(h);", "vm_steps++;", "uint8_t v = mem_rd8(p);", "cpu.ax = 1;", "cpu.sp -= 2;",
        "s = g_randSeed;", "a = 0x14204ee0u;", "p = (uint8_t *)w16q_screen(&w, &h);",
        "fr_enter(&FR_X, ra);", "VM_API_ENTER();", "w16_queue_post(0, 1, 2, 3);",
    ]
    good = [
        '#include "w16_obs.h"', "/* w16_GetDC in a comment */", 'printf("w16_x");',
        "q = w16q_wnd(h, &o);", "if (cpu.ax == 1) {", "const uint8_t *p = w16q_screen(&w, &h);",
        "p = (const uint8_t *)w16q_screen(&w, &h);", "OBS_P_RandomBelow;",
    ]
    for s in bad:
        code = strip_code(s)
        if not any(rx.search(code) for rx, _ in FORBIDDEN_PRESENT):
            errors.append("selftest: not caught: %s" % s)
    for s in good:
        code = strip_code(s)
        if INCLUDE_EXEMPT.match(code):
            continue
        hit = [w for rx, w in FORBIDDEN_PRESENT if rx.search(code)]
        if hit:
            errors.append("selftest: wrongly caught (%s): %s" % (hit[0], s))
    if not any(rx.search("x = RandomBelow(6);") for rx, _ in FORBIDDEN_AREA_C):
        errors.append("selftest: area C RandomBelow( not caught")
    if any(rx.search("k = OBS_P_RandomBelow;") for rx, _ in FORBIDDEN_AREA_C):
        errors.append("selftest: area C OBS_P_RandomBelow wrongly caught")
    for bad_c in ("p = vm_seg(1);", "w16_PostMessage(h, 1, 0, 0);", "x = g_randSeed;", "post_event(&e);"):
        if not any(rx.search(strip_code(bad_c)) for rx, _ in FORBIDDEN_AREA_C):
            errors.append("selftest: area C not caught: %s" % bad_c)
    if i1_errors("pdos_x.c", strip_code("static void f(void)\n{\n    e.type = HOST_EV_KEYDOWN;\n}\n")) != 1:
        errors.append("selftest: I1: a host event in another DOS module not caught")
    if i1_errors("pdos_x.h", strip_code("/* HOST_EV_KEYDOWN in a comment */\n")) != 0:
        errors.append("selftest: I1: a comment wrongly caught")
    if i1_errors("pdos_seq.c", strip_code("static int pdos_seq_autocontinue_release(void)\n{\n"
                                          "    e.type = HOST_EV_KEYUP;\n}\nstatic void g(void)\n{\n"
                                          "    e.type = HOST_EV_KEYUP;\n}\n")) != 1:
        errors.append("selftest: I1: pdos_seq.c outside its exception not caught (or the exception caught)")
    if i1_errors("pdos_reskin.c", strip_code("int pdos_r_advice_post(void)\n{\n    e.type = HOST_EV_KEYDOWN;\n}\n"
                                            "static void g(void)\n{\n    e.type = HOST_EV_KEYUP;\n}\n")) != 1:
        errors.append("selftest: I1: pdos_reskin.c outside its exception (extension D7g) not caught")
    if i1_errors("pdos_adapt.c", strip_code("int f(void)\n{\n    return HOST_EV_CHAR;\n}\n")) != 0:
        errors.append("selftest: I1: the filter stage wrongly caught")
    sample = strip_code("static void a(void)\n{\n    w16_screen_dirty(&r);\n}\n"
                        "static void b(void)\n{\n    w16_screen_dirty(&r);\n    W16_OBS_DRAW(&o);\n}\n")
    names = [n for n, _ in functions(sample)]
    if names != ["a", "b"]:
        errors.append("selftest: functions() found %s" % names)
    if split_top("a, f(b, c), {d, e}, g") != ["a", "f(b, c)", "{d, e}", "g"]:
        errors.append("selftest: split_top")
    if parse_u32("0x11E006C5u") != 0x11E006C5 or parse_u32("0u") != 0 or parse_u32("OBS_P_X") is not None:
        errors.append("selftest: parse_u32")


def i1_errors(base, code, errors=None):
    """I1 (extension D4c1): the HOST_EV_ tokens of DOS module `base` (stripped code) outside the
    allowed places; returns their count, appending a message each when errors is given"""
    if base in I1_FILES and I1_FILES[base] is None:
        return 0
    allowed = I1_FILES.get(base)
    spans = []
    if allowed is not None:
        pos = 0
        for name, body in functions(code):
            k = code.find(body, pos)
            if k < 0:
                continue
            if name == allowed:
                spans.append((k, k + len(body)))
            pos = k + len(body)
    count = 0
    for m in HOST_EV.finditer(code):
        if any(a <= m.start() < b for a, b in spans):
            continue
        count += 1
        if errors is not None:
            errors.append("present/dos/%s:%d: %s outside the filter stage (I1, area C)" %
                          (base, code.count("\n", 0, m.start()) + 1, m.group(0)))
    return count


def main():
    errors = []
    selftest(errors)
    for path in present_files():
        scan(path, FORBIDDEN_PRESENT, errors)
    area_c = sorted(glob.glob(os.path.join(PRESENT, "dos", "pdos_*.c")))
    if os.path.isfile(os.path.join(PRESENT, "input.c")):
        area_c.append(os.path.join(PRESENT, "input.c"))
    area_c += sorted(glob.glob(os.path.join(PRESENT, "dos", "pdos_*.h")))     # extension D4c1
    for path in area_c:
        scan(path, FORBIDDEN_AREA_C, errors)
        code = strip_code(read(path))
        for m in AREA_C_IF_CHECKED.finditer(code):
            errors.append("%s:%d: #if CIV_CHECKED (area C)" % (rel(path), code.count("\n", 0, m.start()) + 1))
    for path in sorted(glob.glob(os.path.join(PRESENT, "dos", "pdos_*.[ch]"))):
        i1_errors(os.path.basename(path), strip_code(read(path)), errors)
    keys, sites = check_tables(errors)
    check_doc_rows(keys, errors)
    check_exit_phases(keys, errors)
    check_callsites(keys, sites, errors)
    check_b_tables(keys, sites, errors)
    check_funnels(errors)
    check_w16_obs_calls(errors)
    check_draw_on(errors)
    for e in errors:
        print("OBS_LINT " + e)
    if errors:
        print("OBS_LINT_FAILED=%d" % len(errors))
        return 1
    print("OBS_LINT_OK files %d probes %d callsites %d" % (len(present_files()), len(keys), len(sites)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
