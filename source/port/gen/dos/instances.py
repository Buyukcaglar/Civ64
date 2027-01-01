"""instances.py - the DOS profile's driver instances (MODERN-52; docs/dos-gfx-ega-record.md 14).

The DOS presenter (present/dos) keeps its state in file-scope variables, one copy a program.  MODERN-52 runs the
three DOS drivers - VGA, EGA and the PC-98's - side by side, each in its own copy, so that a switch between them
shows the chosen driver's picture at once (as the other graphics profiles, which all listen from the run's start).
Instance 0 (the VGA driver's) is present/dos itself, compiled as before.  Instances 1 (EGA) and 2 (PC-98) are the
same sources compiled again under a namespace: every external name a stateful module defines (all begin pdos_) is
renamed pdE_ or pdP_ by a generated header, as present/patari_namespace.h does for the Atari ST's copy of the Amiga's
scenes.  The modules without state of their own (the tables, the fonts, the pictures' decoders, the sound
drivers) and the two file stores (pdos_assets, pdos_p98st) stay single, shared by the three.

  python -B gen/dos/instances.py gen
      writes present/dosx/pdosx_ns1.h, pdosx_ns2.h and the wrappers present/dosx/pdE_*.c, pdP_*.c (each defines
      PDOS_INSTANCE, includes its namespace and the module's source); build.cmd and build-mac.sh run it at every
      build.  Stale wrappers of removed modules are deleted.
  python -B gen/dos/instances.py check
      verifies that the generated files are current and that a shared module uses no instance's name (except
      pdos_assets' use of the shape sets: instance 0's, the others open their own); INSTANCES_OK, or
      INSTANCES_FAIL and exit 1.

The external definitions are found in the sources (top-level definitions not static, typedef or extern), the same
set the compiler's objects export (checked against dumpbin when this was written: all 67 modules equal).
"""
from __future__ import annotations

import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(os.path.dirname(HERE))
DOS = os.path.join(PORT, "present", "dos")
OUT = os.path.join(PORT, "present", "dosx")

# the modules every instance shares: no file-scope state, or a file store opened once a run
SHARED = {
    "pdos_adapt_tab", "pdos_audio", "pdos_charmap", "pdos_exe", "pdos_fce", "pdos_font", "pdos_opl", "pdos_opn",
    "pdos_p98", "pdos_p98pins", "pdos_pic", "pdos_registry", "pdos_scene_tab", "pdos_snd", "pdos_tables",
    "pdos_text", "pdos_x86",
    "pdos_assets", "pdos_p98st",
}
# a shared module's allowed uses of an instance's names (instance 0's): pdos_assets opens and closes instance 0's
# shape sets; instances 1 and 2 open their own (pdos_profile.c)
ALLOWED = {("pdos_assets", n) for n in ("pdos_shapes_close", "pdos_shapes_open", "pdos_shapes_open_ega",
                                        "pdos_shapes_table", "pdos_shapes_table_ega")}
# pdos_p98st's DAC writes note instance 0's DAC write serial (MODERN-44); the DAC's own gen, which they bump too, is
# what an instance's pointer key reads for its own machines
ALLOWED |= {("pdos_p98st", "pdos_dac_note_write")}
INSTANCES = ((1, "pdE_", "EGA"), (2, "pdP_", "PC-98"))


def strip(s):
    s = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
    s = re.sub(r"//[^\n]*", "", s)
    s = re.sub(r'"(\\.|[^"\\\n])*"', '""', s)
    s = re.sub(r"'(\\.|[^'\\\n])*'", "''", s)
    # a macro call alone on a line (the published source's NO_PROGRAM(name)) has no ';': it is not part of a definition
    s = re.sub(r"(?m)^[A-Z][A-Z0-9_]*\(\w*\)[ \t]*$", "", s)
    return s


def defs_of(path):
    """the external names a source defines at file scope"""
    s = strip(open(path, encoding="latin-1").read())
    out = set()
    depth = 0
    stmt = ""
    for line in s.split("\n"):
        if depth == 0 and line.lstrip().startswith("#"):
            continue
        for ch in line:
            if ch == "{":
                if depth == 0:
                    c = " ".join(stmt.split())
                    if c and not re.match(r"(static|typedef|extern|struct|enum|union)\b", c):
                        m = re.search(r"\b(pdos_\w+)\s*\(", c)
                        if m and c.endswith(")"):
                            out.add(m.group(1))
                        else:
                            m = re.search(r"\b(pdos_\w+)\s*(\[[^\]]*\])*\s*=\s*$", c)
                            if m:
                                out.add(m.group(1))
                    stmt = ""
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    stmt = ""
            elif depth == 0:
                if ch == ";":
                    c = " ".join(stmt.split())
                    if c and not re.match(r"(static|typedef|extern)\b", c) and "(" not in c.split("=")[0]:
                        m = re.search(r"\b(pdos_\w+)\s*(\[[^\]]*\])*\s*(=.*)?$", c)
                        if m:
                            out.add(m.group(1))
                    stmt = ""
                else:
                    stmt += ch
        if depth == 0:
            stmt += " "
    return out


def modules():
    return sorted(os.path.splitext(os.path.basename(p))[0] for p in glob.glob(os.path.join(DOS, "pdos_*.c")))


def names_of(mods):
    own = {}
    for m in mods:
        for n in defs_of(os.path.join(DOS, m + ".c")):
            own[n] = m
    return own


def generated():
    """{path: text} of every generated file"""
    mods = modules()
    own = names_of(mods)
    inst = sorted(n for n, m in own.items() if m not in SHARED)
    files = {}
    for k, prefix, label in INSTANCES:
        lines = ["/* GENERATED by gen/dos/instances.py (MODERN-52): do not edit.  The DOS profile's %s driver's instance"
                 % label,
                 " * (instance %d): the external names of present/dos's stateful modules renamed %s... (the shared modules'"
                 % (k, prefix),
                 " * names kept).  Included first by each present/dosx/%s*.c. */" % prefix,
                 "#ifndef PDOSX_NS%d_H" % k, "#define PDOSX_NS%d_H" % k,
                 "#define PDOS_INSTANCE %d" % k]
        lines += ["#define %s %s%s" % (n, prefix, n[len("pdos_"):]) for n in inst]
        lines += ["#endif", ""]
        files[os.path.join(OUT, "pdosx_ns%d.h" % k)] = "\r\n".join(lines)
        for m in mods:
            if m in SHARED:
                continue
            body = ["/* GENERATED by gen/dos/instances.py (MODERN-52): do not edit.  present/dos/%s.c in the DOS profile's"
                    % m,
                    " * %s driver's instance (%d). */" % (label, k),
                    '#include "pdosx_ns%d.h"' % k,
                    '#include "../dos/%s.c"' % m, ""]
            files[os.path.join(OUT, "%s%s.c" % (prefix, m[len("pdos_"):]))] = "\r\n".join(body)
    return files, own


def check_shared(own, log):
    ok = True
    for m in sorted(SHARED):
        path = os.path.join(DOS, m + ".c")
        if not os.path.exists(path):
            continue
        s = strip(open(path, encoding="latin-1").read())
        used = set(re.findall(r"\bpdos_\w+", s))
        bad = sorted(n for n in used if n in own and own[n] not in SHARED and (m, n) not in ALLOWED)
        if bad:
            log("FAIL shared %s uses instance names: %s" % (m, " ".join(bad[:8])))
            ok = False
    for p in glob.glob(os.path.join(PORT, "present", "**", "*.[ch]"), recursive=True):
        if os.path.dirname(p) == OUT:
            continue
        if re.search(r"\bpd[EP]_\w", strip(open(p, encoding="latin-1").read())):
            log("FAIL the prefixes pdE_/pdP_ are taken in %s" % os.path.relpath(p, PORT))
            ok = False
    return ok


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "check"
    files, own = generated()
    out = []
    log = out.append
    if cmd == "gen":
        os.makedirs(OUT, exist_ok=True)
        for path, text in files.items():
            data = text.encode("ascii")
            if not os.path.exists(path) or open(path, "rb").read() != data:
                with open(path, "wb") as f:
                    f.write(data)
        for p in glob.glob(os.path.join(OUT, "pd[EP]_*.c")) + glob.glob(os.path.join(OUT, "pdosx_ns*.h")):
            if p not in files:
                os.remove(p)
        if not check_shared(own, log):
            print("\n".join(out))
            return 1
        print("INSTANCES_GEN %d files" % len(files))
        return 0
    ok = check_shared(own, log)
    for path, text in files.items():
        if not os.path.exists(path) or open(path, "rb").read() != text.encode("ascii"):
            log("FAIL stale %s" % os.path.relpath(path, PORT))
            ok = False
    extra = [p for p in glob.glob(os.path.join(OUT, "pd[EP]_*.c")) if p not in files]
    for p in extra:
        log("FAIL extra %s" % os.path.relpath(p, PORT))
        ok = False
    print("\n".join(out))
    print("INSTANCES_OK" if ok else "INSTANCES_FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
