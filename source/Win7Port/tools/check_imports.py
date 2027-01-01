"""check_imports.py - Win7Port: every function civ64.exe imports must be on tools/win7-imports.txt.

    python check_imports.py <dumpbin /imports output> <allowlist>

Prints WIN7_IMPORTS_OK with the count, or each unlisted import and WIN7_IMPORTS_FAIL (exit 1).
"""
import re
import sys


def imports(path):
    found = set()
    dll = None
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            s = line.strip()
            if s == "Summary":                 # the section sizes follow ("1000 .data"), not imports
                break
            if re.fullmatch(r"[A-Za-z0-9_.-]+\.dll", s, re.IGNORECASE):
                dll = s.lower()
                continue
            # an import by name: "<hint> <name>"; by ordinal: "Ordinal <n>"
            m = re.fullmatch(r"([0-9A-Fa-f]+)\s+(\S+)", s)
            if dll is not None and m:
                found.add(dll + "!" + m.group(2))
                continue
            m = re.fullmatch(r"Ordinal\s+(\d+)", s)
            if dll is not None and m:
                found.add(dll + "!#" + m.group(1))
    return found


def allowed(path):
    with open(path, encoding="utf-8") as f:
        return {s.strip().lower().split("!", 1)[0] + "!" + s.strip().split("!", 1)[1]
                for s in f if s.strip() and not s.lstrip().startswith("#")}


def main():
    got = imports(sys.argv[1])
    ok = allowed(sys.argv[2])
    if not got:
        print("WIN7_IMPORTS_FAIL no imports read from " + sys.argv[1])
        return 1
    bad = sorted(got - ok)
    for b in bad:
        print("not on the Windows 7 allowlist: " + b)
    if bad:
        print("WIN7_IMPORTS_FAIL %d of %d" % (len(bad), len(got)))
        return 1
    print("WIN7_IMPORTS_OK %d imports" % len(got))
    return 0


if __name__ == "__main__":
    sys.exit(main())
