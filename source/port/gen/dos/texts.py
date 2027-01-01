"""texts.py - the DOS text file (*.TXT) reader of extension phase D0 (prompt 6 items 1 and 5).

Parses the 13 hash-pinned DOS texts (a copy in build/dosdata) into the records the DOS program
reads and prints their structure (counts and offsets only, never text).  The parsed records, text
included, go only to build/dos/view/texts/<NAME>.json.  No DOS bytes are copied into the
repository; this is a reader.  Formats and addresses are in docs/dos/FORMATS.md.

  python -B gen/dos/texts.py view [--dosdata build/dosdata] [--out build/dos/view/texts]
      prints the structure of every *.TXT and writes the JSON records.  <out> must lie under
      claude/port/build/ (else exit 2, nothing written).
  python -B gen/dos/texts.py check [--dosdata build/dosdata]
      parses everything without writing, simulates the DOS section lookup for every section
      name, prints the structure and TEXTS_OK, or TEXTS_FAIL and exits 1.

Two kinds of file (DOS listing):
* Section files (KING, HELP, ERROR, PRODUCE, BLURB0..4), read by R:1F4D:01AD(file, name): a
  528-byte index area made as 8 text lines of 64 ASCII '0' and CR LF (DOS file), a blank line,
  then CR LF lines.  The index is read in binary: the slot for hash h (0..255) is the word at
  2 * (h + h / 32), i.e. word h % 32 of template line h / 32, so the CR LF words are never probed.
  A slot holds the file offset of a '*' header line, or is empty (ASCII "00", or <= 01FFh).  A
  line starting with '*' names a section; consecutive '*' lines name the same text; the text runs
  to the next '*' line.  h = (sum of name[i] * i) & 0FFh; a slot whose line does not equal the
  name sends the search to h = (h + 1) & 0FFh.  An empty slot makes the reader scan the lines from
  offset 0200h and then write the found offset into that slot (the file is reopened "r+b": the
  index is a cache the game fills in).
* Line files (INTRO, CREDITS, STORY) read line by line with fscanf("%[^\\n]\\n") in text mode
  ("rt"): CR LF becomes LF, ^Z ends the file, and the "\\n" directive also skips blank lines and
  the next line's leading blanks (MS C run time).  INTRO3.TXT is named nowhere in the program.
"""
import argparse
import glob
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import png  # noqa: E402  (out_dir only)

SECTION_FILES = ("KING.TXT", "HELP.TXT", "ERROR.TXT", "PRODUCE.TXT", "BLURB0.TXT", "BLURB1.TXT",
                 "BLURB2.TXT", "BLURB3.TXT", "BLURB4.TXT")
LINE_FILES = ("INTRO.TXT", "INTRO3.TXT", "CREDITS.TXT", "STORY.TXT")
INDEX_BYTES = 526          # probed words 0..262: max slot 255 + 255 / 32 = 262
TEMPLATE_BYTES = 528       # 8 lines of 64 '0' + CR LF
LINEAR_START = 0x200       # R:1F4D:02CD
LINE_BUFFER = 256          # [bp-0100h] of R:1F4D:01AD
WS = b" \t\n\r\v\f"


class TextError(Exception):
    pass


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def text_mode(data, offset):
    """The bytes a "rt" stream yields from `offset`: CR LF -> LF, stop at ^Z (MS C run time)."""
    out = bytearray()
    i = offset
    n = len(data)
    while i < n:
        b = data[i]
        if b == 0x1A:
            break
        if b == 0x0D and i + 1 < n and data[i + 1] == 0x0A:
            i += 1
            continue
        out.append(b)
        i += 1
    return bytes(out)


def scan_lines(stream):
    """fscanf("%[^\\n]\\n") repeated: a list of (start index in stream, line bytes)."""
    lines = []
    i = 0
    n = len(stream)
    while i < n:
        start = i
        j = stream.find(b"\n", i)
        if j < 0:
            j = n
        if j == i:                      # %[ matches nothing: fscanf stops (only at the start)
            break
        lines.append((start, stream[i:j]))
        i = j
        while i < n and stream[i] in WS:
            i += 1
    return lines


def file_offsets(data, offset):
    """Map from text-mode stream index (from `offset`) to file offset."""
    m = []
    i = offset
    n = len(data)
    while i < n:
        b = data[i]
        if b == 0x1A:
            break
        if b == 0x0D and i + 1 < n and data[i + 1] == 0x0A:
            i += 1
            continue
        m.append(i)
        i += 1
    m.append(i)
    return m


def first_line_at(data, offset):
    if offset >= len(data):
        return None
    ls = scan_lines(text_mode(data, offset))
    return ls[0][1] if ls else None


def name_hash(name):
    """R:1F4D:01C5..01EA: the 16-bit sum of (signed) name[i] * i, then the high byte cleared
    (mov byte [bp-0101h], 0)."""
    h = 0
    for i, c in enumerate(name):
        h = s16(h + s16((c if c < 0x80 else c - 0x100) * i))
    return h & 0xFF


def lookup(data, name, linear_lines):
    """R:1F4D:01AD's search for `name` in the file as distributed.  Returns a dict: how
    ("index": a slot points at a line equal to the name; "linear": an empty slot was reached
    first, the reader scans from 0200h and would store the found offset in that slot)."""
    h = name_hash(name)
    probes = 0
    while probes < 256:
        probes += 1
        slot = h + h // 32                    # h is 0..255 here: slot 0..262
        v = struct.unpack_from("<H", data, 2 * slot)[0]
        if v > 0x1FF and v != 0x3030:
            if first_line_at(data, v) == name:
                return {"how": "index", "probes": probes, "slot": slot, "offset": v}
            h = (h + 1) & 0xFF
            continue
        for pos, line in linear_lines:
            if line == name:
                return {"how": "linear", "probes": probes, "slot": slot, "offset": pos}
        return {"how": "missing", "probes": probes, "slot": slot}
    return {"how": "loop", "probes": probes}


def parse_sections(data):
    """The section file as R:1F4D:01AD sees it."""
    if len(data) < INDEX_BYTES:
        raise TextError("shorter than the index")
    slots = struct.unpack_from("<%dH" % (INDEX_BYTES // 2), data, 0)
    used = [(i, v) for i, v in enumerate(slots) if v > 0x1FF and v != 0x3030]
    empty00 = sum(1 for v in slots if v == 0x3030)
    low = sum(1 for v in slots if v <= 0x1FF)
    stream = text_mode(data, LINEAR_START)
    fmap = file_offsets(data, LINEAR_START)
    lines = [(fmap[s], ln) for s, ln in scan_lines(stream)]
    text_lines = [(o, ln) for o, ln in lines if o >= INDEX_BYTES]
    sections = []
    i = 0
    while i < len(text_lines):
        off, ln = text_lines[i]
        if not ln.startswith(b"*"):
            i += 1
            continue
        names = []
        while i < len(text_lines) and text_lines[i][1].startswith(b"*"):
            names.append(text_lines[i])
            i += 1
        body = []
        while i < len(text_lines) and not text_lines[i][1].startswith(b"*"):
            body.append(text_lines[i])
            i += 1
        sections.append({"names": [(o, n) for o, n in names], "body": body,
                         "terminated": i < len(text_lines)})
    return {"slots": slots, "used": used, "empty00": empty00, "low": low, "lines": lines,
            "text_lines": text_lines, "sections": sections}


def raw_stats(data):
    z = data.find(b"\x1a")
    body = data[:z] if z >= 0 else data
    return {"size": len(data), "first_ctrl_z": z, "ends_with_ctrl_z": data[-1:] == b"\x1a",
            "crlf": data.count(b"\r\n"), "bare_cr": body.count(b"\r") - body.count(b"\r\n"),
            "bare_lf": body.count(b"\n") - body.count(b"\r\n"),
            "first_star": data.find(b"*")}


def check_section_file(name, data, out):
    bad = []
    p = parse_sections(data)
    rs = raw_stats(data)
    secs = p["sections"]
    all_names = [(o, n) for s in secs for o, n in s["names"]]
    real = [s for s in secs if s["body"]]
    marker = secs[-1] if secs else None
    # slot kinds: header pointer, CR LF of the "0" template lines, other (stale) offset
    starts = {o: n for o, n in all_names}
    kinds = {"header": 0, "crlf": 0, "stale": 0, "stale_plus1": 0}
    for i, v in p["used"]:
        if v in starts:
            kinds["header"] += 1
        elif v == 0x0A0D:
            kinds["crlf"] += 1
        else:
            kinds["stale"] += 1
            if v - 1 in starts:
                kinds["stale_plus1"] += 1
            if first_line_at(data, v) in starts.values():
                bad.append("slot %d: stale offset %d reads a section name" % (i, v))
    names_only = [n for o, n in all_names]
    first_of = {}
    for o, n in all_names:
        first_of.setdefault(n, o)
    duplicates = len(names_only) - len(first_of)
    # lookup simulation for every name
    hows = {}
    last_block = LINEAR_START + (len(data) - LINEAR_START) // 512 * 512
    linear_last_block = 0
    linear_lines = [(o, ln) for o, ln in p["lines"]]
    for o, n in all_names:
        r = lookup(data, n, linear_lines)
        hows[r["how"]] = hows.get(r["how"], 0) + 1
        if r["how"] in ("missing", "loop"):
            bad.append("name at %d: lookup %s" % (o, r["how"]))
        elif r["offset"] != first_of[n]:
            bad.append("name at %d: lookup found %d" % (o, r["offset"]))
        if r["how"] == "linear" and o >= last_block:
            linear_last_block += 1
    if any(s["body"] and not s["terminated"] for s in secs):
        bad.append("a section with text runs to end of file without a following '*' line")
    maxlen = max((len(ln) for o, ln in p["text_lines"]), default=0)
    if maxlen >= LINE_BUFFER:
        bad.append("line of %d bytes overflows the 256-byte buffer" % maxlen)
    idx_ctrl_z = [i for i in range(LINEAR_START, INDEX_BYTES) if data[i] == 0x1A]
    if idx_ctrl_z:
        bad.append("^Z inside the index after 0200h: the linear scan ends at once")
    if any(data[64 + 66 * k:66 + 66 * k] != b"\r\n" for k in range(TEMPLATE_BYTES // 66)):
        bad.append("index area is not 8 lines of 64 bytes and CR LF")
    content = sum(len(s["body"]) for s in secs)
    out.update({"kind": "section", "raw": rs, "slots_used": len(p["used"]),
                "slots_00": p["empty00"], "slots_low": p["low"], "header_lines": len(all_names),
                "sections_with_text": len(real), "alias_groups": sum(
                    1 for s in secs if len(s["names"]) > 1),
                "last_header_offset": marker["names"][-1][0] if marker else None,
                "last_header_has_text": bool(marker and marker["body"]),
                "text_lines": content, "max_line": maxlen,
                "carets": sum(ln.count(b"^") for o, ln in p["text_lines"]),
                "dollar_tokens": sum(ln.count(b"$") for o, ln in p["text_lines"]),
                "lookups": hows, "first_header_offset": all_names[0][0] if all_names else None,
                "slot_kinds": kinds, "final_buffer_block": last_block,
                "linear_in_final_block": linear_last_block, "duplicate_names": duplicates})
    out["_records"] = [{"names": [n.decode("latin-1") for o, n in s["names"]],
                        "offsets": [o for o, n in s["names"]],
                        "lines": [ln.decode("latin-1") for o, ln in s["body"]]} for s in secs]
    return bad


def check_line_file(name, data, out):
    bad = []
    rs = raw_stats(data)
    lines = scan_lines(text_mode(data, 0))
    fmap = file_offsets(data, 0)
    raw_lines = data[:rs["first_ctrl_z"]].split(b"\r\n") if rs["first_ctrl_z"] >= 0 else []
    if raw_lines and raw_lines[-1] == b"":
        raw_lines = raw_lines[:-1]
    lead_blank = sum(1 for ln in raw_lines[1:] if ln[:1] in (b" ", b"\t"))
    out.update({"kind": "lines", "raw": rs, "file_lines": len(raw_lines),
                "fscanf_records": len(lines), "max_line": max((len(l) for s, l in lines),
                                                              default=0),
                "lines_with_leading_blank_lost": lead_blank,
                "blank_lines_skipped": sum(1 for ln in raw_lines if ln == b""),
                "short_records_le3": sum(1 for s, l in lines if len(l) <= 3),
                "bytes_ge_80": sum(1 for b in data if b >= 0x80)})
    out["_records"] = [{"offset": fmap[s], "text": l.decode("cp437")} for s, l in lines]
    if not rs["ends_with_ctrl_z"]:
        bad.append("no ^Z at the end")
    if name == "INTRO.TXT" and len(lines) < 12:
        bad.append("O1:0000 reads 12 lines, file has %d" % len(lines))
    if name == "CREDITS.TXT" and len(lines) < 24:
        bad.append("O2 reads 24 lines, file has %d" % len(lines))
    return bad


def run(args, write):
    paths = sorted(glob.glob(os.path.join(args.dosdata, "*.TXT")))
    names = [os.path.basename(p) for p in paths]
    failures = 0
    missing = [n for n in SECTION_FILES + LINE_FILES if n not in names]
    for n in missing:
        print("%-12s missing" % n)
    failures += len(missing)
    for path in paths:
        name = os.path.basename(path)
        data = open(path, "rb").read()
        out = {"name": name}
        try:
            if name in SECTION_FILES:
                bad = check_section_file(name, data, out)
            elif name in LINE_FILES:
                bad = check_line_file(name, data, out)
            else:
                bad = ["not read by the program (no reader known)"]
        except TextError as e:
            bad = [str(e)]
        rs = out.get("raw", {})
        if out.get("kind") == "section":
            k = out["slot_kinds"]
            print("%-12s %6d bytes  index: %3d header, %d CR LF, %d stale (%d at +1), %3d '00',"
                  " %d low | headers %3d (first at %d, last at %d%s), with text %3d, alias groups"
                  " %d, text lines %4d, max line %3d, '^' %3d, '$' %2d | lookups %s (%d linear in"
                  " the final block from %d), %d duplicate name(s) | ^Z first %d" % (
                      name, rs["size"], k["header"], k["crlf"], k["stale"], k["stale_plus1"],
                      out["slots_00"], out["slots_low"], out["header_lines"],
                      out["first_header_offset"] or -1, out["last_header_offset"] or -1,
                      "" if not out["last_header_has_text"] else " with text",
                      out["sections_with_text"], out["alias_groups"], out["text_lines"],
                      out["max_line"], out["carets"], out["dollar_tokens"],
                      ",".join("%s %d" % kv for kv in sorted(out["lookups"].items())),
                      out["linear_in_final_block"], out["final_buffer_block"],
                      out["duplicate_names"], rs["first_ctrl_z"]))
        elif out.get("kind") == "lines":
            print("%-12s %6d bytes  lines: %d CR LF lines, %d fscanf records, max %d, %d short (<=3),"
                  " %d blank skipped, %d lose a leading blank, %d bytes >= 80h | ^Z at %d" % (
                      name, rs["size"], out["file_lines"], out["fscanf_records"],
                      out["max_line"], out["short_records_le3"], out["blank_lines_skipped"],
                      out["lines_with_leading_blank_lost"], out["bytes_ge_80"],
                      rs["first_ctrl_z"]))
        for b in bad:
            print("    FAIL", b)
        failures += bool(bad)
        if write:
            os.makedirs(args.out, exist_ok=True)
            with open(os.path.join(args.out, name[:-4] + ".json"), "w", encoding="utf-8") as f:
                json.dump(out, f, indent=1, ensure_ascii=False)
    return failures


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    port = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("check")
    c.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    v = sub.add_parser("view")
    v.add_argument("--dosdata", default=os.path.join(port, "build", "dosdata"))
    v.add_argument("--out", default=os.path.join(port, "build", "dos", "view", "texts"))
    args = ap.parse_args(argv)
    if args.cmd == "view":
        args.out = png.out_dir(args.out)                # build/ only (prompt 6.1; exits 2)
    failures = run(args, args.cmd == "view")
    if args.cmd == "check":
        print("TEXTS_OK" if failures == 0 else "TEXTS_FAIL")
    else:
        print("records written to", args.out, "; failing files:", failures)
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
