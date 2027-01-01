"""pdos_scene_check.py - the DOS profile's scene table and font map against DOS-PROFILE.md (extension D4a;
ext-d1-draft-B.md 9.1, 10.1; DOS-PROFILE.md 1.1..1.5, 1.8 and 2.4).  Read-only: it reads
docs/DOS-PROFILE.md, present/obs_tables.h, present/dos/pdos_scene_tab.c, present/dos/pdos_fontmap.c and
core/*.c, and writes nothing.

Scene table (141 rows, one per document row, in order):
  * the row number, the class (N, R, A, W), the timeline bits (TD, TC, TX, TS) and the first adapter the
    row names agree with the document's columns (an adapter cell with no I-name, "as row N" or
    "per scene", is PDOS_AD_UNSET);
  * the entry key's function name appears in the document's probe cell and, where the document gives its
    address after the name, the address is the observer's; a call site in the table is a return address
    whose call instruction the document names (same segment, 3..8 bytes before the return address);
  * a dialog template number in the table appears in the document row; a GR_DialogOpen row of 1.2 carries
    the number the row's label starts with;
  * the class counts are those of 1.8 (141 rows: 57 N, 44 R, 30 A, 10 W).
That the keys and call sites exist in the observer's tables and have the phases a row needs is
obs_lint.py's check_b_tables; this script does not repeat it.

Font map: the rows of pdos_fontmap.c agree with DOS-PROFILE.md 2.4 (ids 1..7 map to the same number, id 333
and family 216 are not drawn, the per-civ ids 200..215 have no static row, the pedia rows are 4 -> 6, 3 -> 7,
7 -> 7), and every row with a call site names a SetCivFont call of core/ with that return address and id
(extension D7a: or a logical text call with that return address after the core's write of that id to the
screen port's font word, in the same function; the report titles of 2.4 F18 map id 7 to font 1).

Exit 0 and a PASS line, or exit 1 with the findings."""
import glob
import os
import re
import sys

PORT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
errors = []
checks = 0
infos = []


def check(cond, msg):
    global checks
    checks += 1
    if not cond:
        errors.append(msg)


def read(*p):
    with open(os.path.join(PORT, *p), encoding="utf-8") as f:
        return f.read()


ADAPTERS = {"intro": "INTRO", "title": "TITLE", "birth": "BIRTH", "setup": "SETUP", "custom": "CUSTOM",
            "text": "TEXT", "menu": "MENU", "stack": "STACK", "wait": "WAIT", "city": "CITY", "report": "REPORT",
            "pedia": "PEDIA", "palace": "PALACE", "space": "SPACE", "play": "PLAY", "menubar": "MENUBAR",
            "pass": "PASS", "none": "NONE"}
TL_BITS = {"TD": 1, "TC": 2, "TX": 4, "TS": 8}
SECTION_CELLS = {"1.1": 9, "1.2": 9, "1.3": 10, "1.4": 9, "1.5": 8}
# (class, probe, tl, adapter) cell index per section
SECTION_COLS = {"1.1": (2, 3, 5, 6), "1.2": (2, 3, 5, 6), "1.3": (3, 4, 6, 7), "1.4": (2, 3, 5, 6),
                "1.5": (2, 1, 4, 5)}
SECTION_ROWS = {"1.1": 9, "1.2": 19, "1.3": 67, "1.4": 13, "1.5": 33}


def parse_doc():
    lines = read("docs", "DOS-PROFILE.md").split("\n")
    rows = []
    sec = None
    for l in lines:
        m = re.match(r"### (1\.[1-6])\b", l)
        if m:
            sec = m.group(1)
            if sec == "1.6":
                break
            continue
        if sec is None or sec not in SECTION_CELLS:
            continue
        m = re.match(r"\| (\d+) \|", l)
        if not m:
            continue
        cells = [c.strip() for c in l.strip().strip("|").split("|")]
        check(len(cells) == SECTION_CELLS[sec], "doc row %s (%s): %d cells, expected %d" %
              (m.group(1), sec, len(cells), SECTION_CELLS[sec]))
        rows.append((sec, cells))
    return rows


def keys_of_observer():
    """OBS_P_ name -> "SSSS:OOOO" (obs_tables.h)"""
    hdr = read("present", "obs_tables.h")
    return {m.group(1): m.group(2) for m in
            re.finditer(r"OBS_P_(\w+) = \d+,\s*/\* ([0-9A-F]{4}:[0-9A-F]{4}) \*/", hdr)}


def parse_code():
    code = read("present", "dos", "pdos_scene_tab.c")
    pat = re.compile(r"^\s*ROW\(\s*(\d+),\s*PDOS_([NRAW]),\s*(\w+),\s*0x([0-9A-F]+)u,\s*(\w+),\s*0x([0-9A-F]+)u,"
                     r"\s*(\w+),\s*(\d+),\s*PDOS_RD_(\w+),\s*PDOS_PAL_(\w+),\s*([^,]+),\s*PDOS_AD_(\w+)\)", re.M)
    rows = []
    for m in pat.finditer(code):
        tl = 0
        for tok in m.group(11).split("|"):
            tok = tok.strip()
            if tok == "0":
                continue
            mm = re.fullmatch(r"PDOS_TL_(T[DCXS])", tok)
            if mm is None:
                errors.append("scene table row %s: timeline term %r" % (m.group(1), tok))
                continue
            tl |= TL_BITS[mm.group(1)]
        rows.append({"row": int(m.group(1)), "cls": m.group(2), "entry": m.group(3), "ra": int(m.group(4), 16),
                     "exit": m.group(5), "exit_ra": int(m.group(6), 16), "exit_at": m.group(7),
                     "dlg": int(m.group(8)), "rd": m.group(9), "pal": m.group(10), "tl": tl, "ad": m.group(12)})
    return rows


def doc_timeline(cell):
    t = re.split(r"\(|\. ", cell, maxsplit=1)[0]
    bits = 0
    for tok in re.findall(r"\bT[DCXS]\b", t):
        bits |= TL_BITS[tok]
    return bits


def doc_adapter(cell):
    m = re.search(r"\bI-([a-z]+)", cell)
    if m is None:
        return "UNSET"
    return ADAPTERS.get(m.group(1), "?" + m.group(1))


def addrs(text):
    out = []
    for m in re.finditer(r"\b([0-9A-F]{4}):([0-9A-F]{4})\b", text):
        out.append((int(m.group(1), 16), int(m.group(2), 16)))
    return out


def site_state(ra, text):
    """"ok": the document names a call instruction 3..8 bytes before ra; "conflict": it names a call site in
    the same segment that is none of those; "absent": it names none in that segment (the observer's table is
    then the only source: informational)"""
    seg, off = ra >> 16, ra & 0xFFFF
    same = False
    for s, o in addrs(text):
        if s != seg:
            continue
        if 3 <= off - o <= 8:
            return "ok"
        same = same or "call site %04X:%04X" % (s, o) in text
    return "conflict" if same else "absent"


def check_scene():
    doc = parse_doc()
    code = parse_code()
    keys = keys_of_observer()
    check(len(doc) == 141, "doc: %d rows in 1.1..1.5, expected 141" % len(doc))
    check(len(code) == 141, "pdos_scene_tab.c: %d ROW rows, expected 141" % len(code))
    alltext = " ".join(" ".join(c[1:]) for sec, c in doc)
    per = {}
    for sec, c in doc:
        per[sec] = per.get(sec, 0) + 1
    for sec, n in SECTION_ROWS.items():
        check(per.get(sec, 0) == n, "doc section %s: %d rows, 1.8 says %d" % (sec, per.get(sec, 0), n))
    for (sec, c), r in zip(doc, code):
        n = int(c[0])
        w = "row %d" % n
        check(r["row"] == n, "%s: the table row is numbered %d" % (w, r["row"]))
        ci, pi, ti, ai = SECTION_COLS[sec]
        dcls = c[ci].strip()[:1]
        check(dcls == r["cls"], "%s: class %s, document %s" % (w, r["cls"], dcls))
        check(r["tl"] == doc_timeline(c[ti]), "%s: timeline bits %d, document %d (%s)" %
              (w, r["tl"], doc_timeline(c[ti]), c[ti][:30]))
        check(r["ad"] == doc_adapter(c[ai]), "%s: adapter %s, document %s (%s)" %
              (w, r["ad"], doc_adapter(c[ai]), c[ai][:30]))
        probe = c[pi]
        rowtext = " ".join(c[1:pi + 1])
        if r["entry"] != "PDOS_NO_KEY":
            name = re.sub(r"^OBS_P_", "", r["entry"])
            check(name in keys, "%s: entry key %s is not an observer probe" % (w, r["entry"]))
            mname = re.search(r"\b%s\b(?:\s+([0-9A-F]{4}:[0-9A-F]{4}))?" % re.escape(name), rowtext)
            if not (sec == "1.2" and name == "GR_DialogOpen"):      # 1.2's header names GR_DialogOpen once
                check(mname is not None, "%s: the document row does not name %s" % (w, name))
            if mname is not None and mname.group(1) and name in keys:
                check(mname.group(1) == keys[name], "%s: %s is %s in the document, %s in the observer" %
                      (w, name, mname.group(1), keys[name]))
            if r["ra"]:
                st = site_state(r["ra"], rowtext)
                check(st != "conflict", "%s: call site 0x%08X conflicts with the document's call site" % (w, r["ra"]))
                if st == "absent":
                    infos.append("row %d: call site 0x%08X is the observer table's (the document names none)" %
                                 (n, r["ra"]))
        if r["exit"] != "PDOS_NO_KEY":
            name = re.sub(r"^OBS_P_", "", r["exit"])
            if r["exit_ra"]:
                st = site_state(r["exit_ra"], alltext)
                if st != "ok":          # the exit's call instruction may be named in no row at all
                    infos.append("row %d: exit call site 0x%08X is the observer table's" % (n, r["exit_ra"]))
            if not re.search(r"\b%s\b" % re.escape(name), alltext):
                infos.append("row %d: exit probe %s is not named by the document (the table's choice)" % (n, name))
        if r["dlg"]:
            check(re.search(r"\b%d\b" % r["dlg"], rowtext) is not None,
                  "%s: dialog %d does not appear in the document row" % (w, r["dlg"]))
        if sec == "1.2" and r["entry"] == "OBS_P_GR_DialogOpen":
            lead = re.match(r"(\d+)\b", c[1])
            check(lead is not None and int(lead.group(1)) == r["dlg"],
                  "%s: GR_DialogOpen row of 1.2 carries dialog %d, the label says %r" % (w, r["dlg"], c[1][:12]))
        if r["entry"] == "PDOS_NO_KEY":
            check(r["ra"] == 0 and r["exit"] == "PDOS_NO_KEY" and r["dlg"] == 0,
                  "%s: a row without an entry key has no call site, exit key or dialog" % w)
    cnt = {k: sum(1 for r in code if r["cls"] == k) for k in "NRAW"}
    doc_txt = read("docs", "DOS-PROFILE.md")
    m = re.search(r"\| Scene table total \| (\d+) \| (\d+) \| (\d+) \| (\d+) \| (\d+) \|", doc_txt)
    check(m is not None, "1.8: no 'Scene table total' row")
    if m:
        want = [int(m.group(i)) for i in range(1, 6)]
        check([sum(cnt.values()), cnt["N"], cnt["R"], cnt["A"], cnt["W"]] == want,
              "class counts %s, 1.8 says %s" % ([sum(cnt.values()), cnt["N"], cnt["R"], cnt["A"], cnt["W"]], want))
    return len(code)


def check_fontmap():
    src = read("present", "dos", "pdos_fontmap.c")
    body = src[src.index("g_rows[] = {"):src.index("#define NROWS")]
    rows = []
    for m in re.finditer(r"\{(-?\d+), (-?\d+), (0x[0-9A-F]+u|0u), (-?\d+), PDOS_FM_(\w+),", body):
        rows.append({"lo": int(m.group(1)), "hi": int(m.group(2)), "ra": int(m.group(3).rstrip("u"), 0),
                     "dos": int(m.group(4)), "label": m.group(5)})
    check(len(rows) == 11, "pdos_fontmap.c: %d rows, expected 11" % len(rows))   # extension D7a: + 2 (F18); D7o: + 1
    # (ShowPediaEntry's TextFont(0) after a page, row 79; DOS-PROFILE 2.4 note in ext-D7o-record.md)
    doc = read("docs", "DOS-PROFILE.md")
    sec = doc[doc.index("### 2.4 Fonts"):doc.index("### 2.5 Cursors")]
    frows = {}
    for l in sec.split("\n"):
        m = re.match(r"\| (F\d+) \|", l)
        if m:
            frows[m.group(1)] = [c.strip() for c in l.strip().strip("|").split("|")]
    check(len(frows) == 18, "2.4: %d rows F1..F18, expected 18" % len(frows))   # extension D7a: F18
    for i in range(1, 8):
        rule = frows.get("F%d" % i, ["", "", "", "", "", ""])[4]
        check(re.fullmatch(r"id %d → font %d" % (i, i), rule) is not None,
              "2.4 F%d: rule %r is not 'id %d → font %d'" % (i, rule, i, i))
    rule_row = [r for r in rows if r["lo"] == 1 and r["hi"] == 8 and r["ra"] == 0]
    check(len(rule_row) == 1 and rule_row[0]["dos"] == 0, "ids 1..8: one site-free row mapping each id to itself")
    f8 = frows.get("F8", [""] * 8)
    check("open" in f8[4], "2.4 F8: the rule is open (the city label font); the code row is an inference")
    for fid, ident in (("F11", 333), ("F12", 216)):
        r = [x for x in rows if x["lo"] <= ident <= x["hi"]]
        check(len(r) == 1 and r[0]["dos"] == -1, "id %d: one row, not drawn (2.4 %s)" % (ident, fid))
    check("not drawn" in frows.get("F11", [""] * 8)[4], "2.4 F11 says 'not drawn'")
    check(frows.get("F12", [""] * 8)[4] == "unchanged" and frows["F12"][2] == "W", "2.4 F12: class W, unchanged")
    check(not [x for x in rows if x["lo"] <= 215 and x["hi"] >= 200], "no static row covers the per-civ ids 200..215")
    check("none: DOS has no per-civ fonts" in frows.get("F10", [""] * 4)[3], "2.4 F10: no static DOS font")
    f4 = frows.get("F4", [""] * 8)[7]
    check("DOS fonts 6 (name) and 7 (category)" in f4 and "ids 4, 3, 7" in f4, "2.4 F4: the Civilopedia note")
    pedia = {(x["lo"], x["dos"]) for x in rows if x["ra"] and x["lo"] == x["hi"] and 0x10680000 <= x["ra"] < 0x10690000}
    check(pedia == {(4, 6), (3, 7), (7, 7)}, "the pedia rows are 4 -> 6, 3 -> 7, 7 -> 7 (got %s)" % sorted(pedia))
    # extension D7a: 2.4 F18, the report titles (id 7 -> font 1 at their sites, inferred)
    f18 = frows.get("F18", [""] * 8)
    check("report title" in f18[1] and f18[4] == "id 7 → font 1" and f18[5].startswith("inferred"),
          "2.4 F18: the report titles, rule 'id 7 → font 1', inferred (got %r)" % (f18[1:6],))
    titles = [x for x in rows if x["lo"] == x["hi"] == 7 and x["ra"] and not 0x10680000 <= x["ra"] < 0x10690000]
    check(len(titles) == 2 and all(x["dos"] == 1 and x["label"] == "INFERRED" for x in titles),
          "the report-title rows: two sites, id 7 -> 1, inferred (got %d)" % len(titles))
    # every site row names a real SetCivFont call (extension D7a: or a logical text call after the core's write
    # of that id to the screen port's font word, with no other write and no function start between them)
    core = ""
    for f in sorted(glob.glob(os.path.join(PORT, "core", "*.c"))):
        with open(f, encoding="utf-8", errors="replace") as fh:
            core += fh.read()
    for x in rows:
        if x["ra"]:
            pat = r"SetCivFont\(0x%08Xu, %d\)" % (x["ra"], x["lo"])
            logical = (r"OF_ScreenPort_fontId\), %d\);(?:(?!OF_ScreenPort_fontId|\n/\* [0-9A-F]{4}:[0-9A-F]{4}  ).)*?"
                       r"\b\w*Text\(0x%08Xu," % (x["lo"], x["ra"]))
            # extension D7o: or the TextFont wrapper's call (1100:0A40, its argument the id: the caller's, inferred)
            wrapper = r"SetCivFont\(0x%08Xu, fontId\)" % x["ra"]
            check(re.search(pat, core) is not None or re.search(logical, core, re.S) is not None or
                  (x["label"] == "INFERRED" and re.search(wrapper, core) is not None),
                  "row id %d site 0x%08X: no such SetCivFont call, nor a logical text call after a font word write "
                  "of that id, in core/" % (x["lo"], x["ra"]))
    for x in rows:
        check(-1 <= x["dos"] <= 9, "row id %d..%d: DOS font %d out of range" % (x["lo"], x["hi"], x["dos"]))
    return len(rows)


def main():
    ns = check_scene()
    nf = check_fontmap()
    for i in infos:
        print("info: " + i)
    if errors:
        for e in errors:
            print("FAIL: " + e)
        print("FAIL pdos_scene_check: %d of %d checks failed" % (len(errors), checks))
        return 1
    print("PASS pdos_scene_check: %d checks, %d scene rows, %d font rows, 0 failed" % (checks, ns, nf))
    return 0


if __name__ == "__main__":
    sys.exit(main())
