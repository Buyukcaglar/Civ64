"""make_rc.py - Win7Port: Civ64-Win7.exe's resource script from claude/port's civ64.rc.

    python make_rc.py <port civ64.rc> <output .rc>

The icon, the menu background and the version (FILEVERSION, PRODUCTVERSION and the version strings) stay
the port's, so Civ64-Win7.exe always carries the current civ64 version; only the file's own names change.
"""
import sys

NAMES = {
    '"FileDescription"': '"Sid Meier\'s Civilization 64bit (civ64) for Windows 7"',
    '"InternalName"': '"civ64-win7"',
    '"OriginalFilename"': '"Civ64-Win7.exe"',
}


def main():
    with open(sys.argv[1], encoding="ascii", newline="") as f:
        lines = f.read().splitlines(keepends=True)
    seen = set()
    out = []
    for line in lines:
        s = line.strip()
        for key, value in NAMES.items():
            if s.startswith("VALUE " + key + ","):
                indent = line[: len(line) - len(line.lstrip())]
                end = line[len(line.rstrip("\r\n")):]
                line = indent + "VALUE " + key + ", " + value + end
                seen.add(key)
        out.append(line)
    missing = sorted(set(NAMES) - seen)
    if missing:
        print("MAKE_RC_FAIL not in " + sys.argv[1] + ": " + ", ".join(missing))
        return 1
    with open(sys.argv[2], "w", encoding="ascii", newline="") as f:
        f.write("".join(out))
    print("MAKE_RC_OK " + sys.argv[2])
    return 0


if __name__ == "__main__":
    sys.exit(main())
