"""Phase-7 bring-up: replay a headless scenario script into a visible civ64.exe window.

Usage (run with C:/Python314/python -B):
    drive_civ64.py NAME|FILE.script [--variant Release] [--timing classic] [--tail-ms 3000] [--rows NAME]

NAME is a scenario of tests/harness/scenarios.py (its script in build/p4/scripts, or
tests/harness/load-save.script / new-game.script).  The run:
  * copies build/gamedata to build/run/c7-NAME without the .wav files (silent) and seeds the
    scenario's edited save from build/p4/saves;
  * starts civ64.exe --data <copy> --scale 1 --timing <t> --dump-frames build/frames/c7-NAME/dump
    --multi-instance without activating its window (extension SI: a civ64 the user has open neither
    blocks this start nor is brought to the front by it);
  * posts each script event to civ64's own window at its time after the launch (keys as
    WM_KEYDOWN/WM_KEYUP, characters as WM_CHAR, mouse as WM_LBUTTONDOWN/UP and WM_MOUSEMOVE at
    scale 1), and answers civ64's own Open/Save dialog with the scenario's --file-answer names;
  * stops civ64 when the scenario's virtual time plus the tail has passed (or when it exits);
  * hashes every dumped frame as the headless harness does (the 640x480 indexes, top-down, then
    the 768-byte palette), keeps the first BMP of each distinct hash and deletes the others, and
    writes hashes.txt and result.txt.

Input goes only to windows of the civ64 process this script started.  Agent check only: a
matching hash means civ64 presented the same virtual screen as the headless scenario; it says
nothing about the original game.
"""
import ctypes
import ctypes.wintypes as wt
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

PORT = Path(__file__).resolve().parents[2]
BUILD = PORT / "build"
sys.path.insert(0, str(PORT / "tests" / "harness"))

user32 = ctypes.WinDLL("user32", use_last_error=True)
WNDENUMPROC = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
user32.EnumWindows.argtypes = [WNDENUMPROC, wt.LPARAM]
user32.GetWindowThreadProcessId.argtypes = [wt.HWND, ctypes.POINTER(wt.DWORD)]
user32.GetClassNameW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
user32.GetWindowTextW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
user32.IsWindowVisible.argtypes = [wt.HWND]
user32.GetWindow.argtypes = [wt.HWND, wt.UINT]
user32.GetWindow.restype = wt.HWND
user32.GetDlgItem.argtypes = [wt.HWND, ctypes.c_int]
user32.GetDlgItem.restype = wt.HWND
user32.SetDlgItemTextW.argtypes = [wt.HWND, ctypes.c_int, wt.LPCWSTR]
user32.GetDlgItemTextW.argtypes = [wt.HWND, ctypes.c_int, wt.LPWSTR, ctypes.c_int]
user32.PostMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
user32.MapVirtualKeyW.argtypes = [wt.UINT, wt.UINT]

WM_KEYDOWN, WM_KEYUP, WM_CHAR, WM_COMMAND = 0x0100, 0x0101, 0x0102, 0x0111
WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_RBUTTONDOWN, WM_RBUTTONUP = 0x200, 0x201, 0x202, 0x204, 0x205
MOUSE = {"move": (WM_MOUSEMOVE, 0), "ldown": (WM_LBUTTONDOWN, 1), "lup": (WM_LBUTTONUP, 0),
         "rdown": (WM_RBUTTONDOWN, 2), "rup": (WM_RBUTTONUP, 0)}
IDC_NAME = 101                                  # host_win32.c host_choose_file
BM_CLICK = 0x00F5
GW_OWNER = 4


def windows_of(pid):
    out = []

    def cb(h, _):
        p = wt.DWORD()
        user32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and user32.IsWindowVisible(h):
            out.append(h)
        return True
    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return out


def cls(h):
    b = ctypes.create_unicode_buffer(64)
    user32.GetClassNameW(h, b, 64)
    return b.value


def text(h):
    b = ctypes.create_unicode_buffer(256)
    user32.GetWindowTextW(h, b, 256)
    return b.value


def scenario(name):
    if name.endswith(".script"):                # an ad-hoc script: '# answer NAME', '# seed PATH=NAME' lines
        script = Path(name)
        answers = [l.split()[2] for l in open(script, encoding="ascii") if l.startswith("# answer ")]
        seeds = [l.split()[2] for l in open(script, encoding="ascii") if l.startswith("# seed ")]
        return script, scenarios_ms(script), answers, seeds, "WATCHDOG"
    import scenarios
    for row in scenarios.SCENARIOS:
        if row[0] == name:
            break
    else:
        raise SystemExit("unknown scenario " + name)
    _, builder, ms, extra, expect, _ = row
    if builder is None:
        script = None
    elif isinstance(builder, str):
        script = PORT / "tests" / "harness" / builder
    else:
        script = BUILD / "p4" / "scripts" / (name + ".script")
    if ms is None:                              # a builder's run length (scenarios.py)
        ms = builder()[1] if callable(builder) else scenarios_ms(script)
    answers = [extra[i + 1] for i in range(len(extra)) if extra[i] == "--file-answer"]
    seeds = [extra[i + 1] for i in range(len(extra)) if extra[i] == "--seed-file"]
    return script, ms, answers, seeds, expect


def scenarios_ms(script):
    last = 0
    for line in open(script, encoding="ascii"):
        m = re.match(r"at (\d+)", line)
        if m:
            last = max(last, int(m.group(1)))
    return last + 3000


TITLE = {"s": 0, "l": 1, "p": 2, "c": 3, "v": 4, "q": 5}   # the title menu's option rows
TITLE_AT_MS = 21219                             # the title menu's first frame in the headless runs
TITLE_ROW_Y, TITLE_ROW_DY, TITLE_ROW_X = 278, 18, 280   # option rows on the virtual screen
TITLE_OK = (398, 370)                           # the OK button


def events(script):
    """the script's events.  The title-menu choice (a letter and Enter, which the headless scripts
    post straight to the menu dialog 2004 at 22.0 s and 22.5 s) becomes what a player does: a
    click on the option, then a click on OK.  (Keys typed at the title menu reach the focused
    OK button, or the game's key queue while the title is still being drawn; see FIDELITY.)"""
    hw = "0"
    out = []
    if script is None:
        return out
    for line in open(script, encoding="ascii"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("hwnd"):
            hw = line.split()[1]
            continue
        f = line.split()
        at = int(f[1])
        if hw == "2004" and f[2] == "char" and 22000 <= at <= 22500:   # the title menu's choice
            c = chr(int(f[3], 16)).lower()
            if c in TITLE:
                y = str(TITLE_ROW_Y + TITLE_ROW_DY * TITLE[c])
                out.append((at, "ldown", [str(TITLE_ROW_X), y], "title"))
                out.append((at + 50, "lup", [str(TITLE_ROW_X), y], "title"))
                continue
            if c == "\r":
                out.append((at, "ldown", [str(TITLE_OK[0]), str(TITLE_OK[1])], "title"))
                out.append((at + 50, "lup", [str(TITLE_OK[0]), str(TITLE_OK[1])], "title"))
                continue
        if f[2] == "char" and hw != "0":        # a character the headless script addressed to a
            k = key_of(int(f[3], 16))           # window: the key a player presses for it
            if k is not None:
                out.append((at, "keydown", k, hw))
                out.append((at + 20, "keyup", k, hw))
                continue
        out.append((at, f[2], f[3:], hw))
    out.sort(key=lambda e: e[0])                # stable: same-time events keep their order
    return out


def key_of(ch):
    """the unshifted key (VK, scan code) whose press civ64's TranslateMessage turns into CH;
    None for characters that need Shift (posted as WM_CHAR)"""
    special = {0x0D: (0x0D, 0x1C), 0x1B: (0x1B, 0x01), 0x20: (0x20, 0x39), 0x08: (0x08, 0x0E)}
    if ch in special:
        vk, sc = special[ch]
    elif 0x61 <= ch <= 0x7A or 0x30 <= ch <= 0x39:
        vk = ch - 0x20 if ch >= 0x61 else ch
        sc = user32.MapVirtualKeyW(vk, 0)
    else:
        return None
    return ["%02X" % vk, "%02X" % sc]


def post(h, what, a):
    if what in ("keydown", "keyup"):
        vk = int(a[0], 16)
        scan = int(a[1], 16) if len(a) > 1 else 0
        lp = 1 | ((scan & 0xFF) << 16) | (0x01000000 if scan & 0x100 else 0)
        if what == "keyup":
            lp |= 0xC0000000
        return user32.PostMessageW(h, WM_KEYDOWN if what == "keydown" else WM_KEYUP, vk, lp)
    if what == "char":
        return user32.PostMessageW(h, WM_CHAR, int(a[0], 16) & 0xFF, 1)
    m, mk = MOUSE[what]
    x, y = int(a[0]), int(a[1])
    return user32.PostMessageW(h, m, mk, ((y & 0xFFFF) << 16) | (x & 0xFFFF))


user32.SendMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, ctypes.c_void_p]
user32.SendMessageW.restype = ctypes.c_ssize_t


def field(dlg, value=None):
    """the name edit's own text, by WM_SETTEXT / WM_GETTEXT sent to the control: SetDlgItemText and
    GetDlgItemText on another process's control reach only its stored caption, not the edit"""
    e = user32.GetDlgItem(dlg, IDC_NAME)
    if value is not None:
        user32.SendMessageW(e, 0x000C, 0, ctypes.c_wchar_p(value))
    b = ctypes.create_unicode_buffer(32)
    user32.SendMessageW(e, 0x000D, 32, ctypes.cast(b, ctypes.c_void_p))
    return b.value


ANSWERED = set()
PENDING = {}                                    # answered dialogs: when OK was sent


def answer_dialogs(pid, main, answers, log):
    """civ64's Open/Save dialog (an owned #32770 with the name edit) gets the next answer;
    any other civ64 dialog is logged once and left alone"""
    open_now = windows_of(pid)
    for h, t in list(PENDING.items()):          # OK sent a second ago and the dialog still open
        if h not in open_now:
            del PENDING[h]
        elif time.perf_counter() - t > 1.0:
            log("file dialog still open (name field '%s'): OK sent again" % field(h))
            user32.PostMessageW(user32.GetDlgItem(h, 1), BM_CLICK, 0, 0)
            PENDING[h] = time.perf_counter()
    for h in open_now:
        if h == main or cls(h) != "#32770" or h in ANSWERED:
            continue
        ANSWERED.add(h)
        if user32.GetDlgItem(h, IDC_NAME) and user32.GetWindow(h, GW_OWNER) == main:
            if not answers:
                log("file dialog '%s' with no answer left: cancelled" % text(h))
                user32.PostMessageW(h, WM_COMMAND, 2, 0)
                return "cancel"
            name = answers.pop(0)
            field(h, name)
            b = field(h)
            user32.PostMessageW(user32.GetDlgItem(h, 1), BM_CLICK, 0, 0)
            log("file dialog '%s': answered %s (name field '%s')" % (text(h), name, b))
            PENDING[h] = time.perf_counter()
            return name
        b = ctypes.create_unicode_buffer(512)
        user32.GetDlgItemTextW(h, 0xFFFF, b, 512)
        return "other:%s:%s" % (text(h), b.value)
    return None


class DebugOutput:
    """civ64's host_log lines (OutputDebugString), read through the DBWIN buffer while the run
    lasts; lines of other processes are discarded unread"""

    def __init__(self):
        import threading
        k32 = ctypes.WinDLL("kernel32", use_last_error=True)
        k32.CreateEventW.restype = wt.HANDLE
        k32.CreateFileMappingW.restype = wt.HANDLE
        k32.CreateFileMappingW.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.DWORD, wt.DWORD, wt.DWORD, wt.LPCWSTR]
        k32.MapViewOfFile.restype = ctypes.c_void_p
        k32.MapViewOfFile.argtypes = [wt.HANDLE, wt.DWORD, wt.DWORD, wt.DWORD, ctypes.c_size_t]
        k32.WaitForSingleObject.argtypes = [wt.HANDLE, wt.DWORD]
        k32.SetEvent.argtypes = [wt.HANDLE]
        self.k32 = k32
        self.ready = k32.CreateEventW(None, False, False, "DBWIN_BUFFER_READY")
        self.data = k32.CreateEventW(None, False, False, "DBWIN_DATA_READY")
        self.map = k32.CreateFileMappingW(wt.HANDLE(-1), None, 4, 0, 4096, "DBWIN_BUFFER")
        self.view = k32.MapViewOfFile(self.map, 4, 0, 0, 4096) if self.map else None
        self.pid = None
        self.lines = []
        self.stop = False
        if self.view and self.ready and self.data:
            self.t = threading.Thread(target=self.loop, daemon=True)
            self.t.start()

    def loop(self):
        self.k32.SetEvent(self.ready)
        while not self.stop:
            if self.k32.WaitForSingleObject(self.data, 100) == 0:
                pid = ctypes.c_uint32.from_address(self.view).value
                if self.pid is not None and pid == self.pid:
                    s = ctypes.string_at(self.view + 4).decode("latin-1").rstrip("\r\n")
                    if s:
                        self.lines.append(s)
                self.k32.SetEvent(self.ready)


def compare(a, b):
    """(pixels whose index differs, palette entries that differ) of two frame dumps"""
    x, y = a.read_bytes(), b.read_bytes()
    ox, oy = int.from_bytes(x[10:14], "little"), int.from_bytes(y[10:14], "little")
    px = sum(1 for i in range(640 * 480) if x[ox + i] != y[oy + i])
    pal = sum(1 for i in range(256) if x[54 + 4 * i: 57 + 4 * i] != y[54 + 4 * i: 57 + 4 * i])
    return px, pal


def frame_hash(path):
    d = path.read_bytes()
    off = int.from_bytes(d[10:14], "little")
    pal = bytearray()
    for i in range(256):
        b, g, r = d[54 + 4 * i], d[55 + 4 * i], d[56 + 4 * i]
        pal += bytes((r, g, b))
    rows = [d[off + y * 640: off + (y + 1) * 640] for y in range(480)]
    return hashlib.sha256(b"".join(reversed(rows)) + bytes(pal)).hexdigest()


def main():
    args = sys.argv[1:]
    name = args[0]
    opt = {"--variant": "Release", "--timing": "classic", "--tail-ms": "3000"}
    for i in range(1, len(args), 2):
        opt[args[i]] = args[i + 1]
    script, ms, answers, seeds, expect = scenario(name)
    if name.endswith(".script"):
        name = Path(name).stem
    rid = "c7-" + name
    run = BUILD / "run" / rid
    out = BUILD / "frames" / rid
    dump = out / "dump"
    for d in (run, out):
        if d.exists():
            shutil.rmtree(d)
    shutil.copytree(BUILD / "gamedata", run)
    for p in run.iterdir():
        os.chmod(p, 0o666)
        if p.suffix.lower() == ".wav":
            p.unlink()
    for s in seeds:
        src, dst = s.split("=")
        shutil.copyfile(src, run / dst)
    dump.mkdir(parents=True)
    lines = []

    def log(s):
        lines.append("%8.3f %s" % (time.perf_counter() - t0, s))

    ev = events(script)
    exe = BUILD / "x64" / opt["--variant"] / "civ64.exe"
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 4                          # SW_SHOWNOACTIVATE
    dbg = DebugOutput()
    t0 = time.perf_counter()
    proc = subprocess.Popen([str(exe), "--data", str(run), "--scale", "1", "--timing", opt["--timing"],
                             "--dump-frames", str(dump), "--multi-instance"], startupinfo=si)
    dbg.pid = proc.pid
    main_h = None
    # the script clock: anchored to civ64's first title-menu frame when the script chooses a title
    # option (the choice then comes 1.58 s after that frame, when the menu reads its own input)
    title_hash = re.search(r"^title\.menu .* sha256 ([0-9a-f]{64})$",
                           (BUILD / "harness" / "features.txt").read_text(encoding="utf-8"), re.M).group(1)
    offset = None if any(e[3] == "title" for e in ev) else 0.0
    wall0 = time.time() - (time.perf_counter() - t0)
    hashed = 0
    i = 0
    exited = None
    while True:
        now = time.perf_counter() - t0
        if proc.poll() is not None:
            exited = proc.returncode
            log("civ64 exited with code %d" % exited)
            break
        if offset is None:
            fs = sorted(dump.glob("frame-*.bmp"))
            for p in fs[hashed:]:
                if p.stat().st_size != 308278:
                    break
                hashed += 1
                if frame_hash(p) == title_hash:
                    offset = (p.stat().st_mtime - wall0) - TITLE_AT_MS / 1000.0 + 0.8
                    log("title menu: %s at %.3f s; script clock offset %.3f s" %
                        (p.name, p.stat().st_mtime - wall0, offset))
                    break
            if offset is None and now > 60.0:
                log("no title menu after 60 s")
                break
        if now >= (offset or 0.0) + (ms + int(opt["--tail-ms"])) / 1000.0:
            break
        if main_h is None:
            for h in windows_of(proc.pid):
                if cls(h) != "#32770":
                    main_h = h
                    log("window %s '%s'" % (cls(h), text(h)))
            if main_h is None:
                time.sleep(0.01)
                continue
        a = answer_dialogs(proc.pid, main_h, answers, log)
        if a is not None and a.startswith("other:"):
            log("civ64 dialog %s" % a)
            break
        while offset is not None and i < len(ev) and ev[i][0] / 1000.0 + offset <= now:
            at, what, a, hw = ev[i]
            if not post(main_h, what, a):
                log("post failed at %d: %s" % (at, what))
            i += 1
        time.sleep(0.005)
    if exited is None:
        for h in windows_of(proc.pid):
            log("open at the end: %s '%s'%s" % (cls(h), text(h), (" (name field '%s')" % field(h)) if cls(h) == "#32770" else ""))
        proc.kill()
        proc.wait()
        log("civ64 stopped (scenario time %d ms + tail)" % ms)
    log("events posted: %d of %d" % (i, len(ev)))
    dbg.stop = True
    (out / "debug.txt").write_text("\n".join(dbg.lines) + "\n", encoding="latin-1")
    log("civ64 debug output: %d lines (debug.txt)" % len(dbg.lines))
    seen = {}
    shown = []                                  # (seconds after launch, hash) of every present
    frames = sorted(dump.glob("frame-*.bmp"))
    with open(out / "hashes.txt", "w", encoding="ascii") as f:
        for p in frames:
            h = frame_hash(p)
            n = int(p.stem.split("-")[1])
            t = p.stat().st_mtime - wall0
            f.write("%d %s %.3f\n" % (n, h, t))
            shown.append((t, h))
            if h in seen:
                p.unlink()
            else:
                seen[h] = n
    log("frames: %d, distinct %d" % (len(frames), len(seen)))
    want = []                                   # the rows this scenario reaches first (features.py)
    feat = (BUILD / "harness" / "features.txt").read_text(encoding="utf-8")
    for row in feat.splitlines():
        m = re.match(r"(\S+) run p4-%s event \d+ \(([^)]*)\).*: frame (\d+) at (\d+) us .* sha256 ([0-9a-f]{64})$"
                     % re.escape(opt.get("--rows", name)), row)
        if m:
            want.append(m.groups())
    pairs = []
    for feature, what, hn, hus, h in want:
        if h in seen:
            log("MATCH %s (%s): civ64 frame %d" % (feature, what, seen[h]))
            continue
        # civ64's present at the same script time (headless frame time + offset + 0.3 s), beside the
        # headless frame: pixel and palette differences
        at = int(hus) / 1e6 + (offset or 0.0) + 0.3
        mine = [x for x in shown if x[0] <= at]
        if not mine or offset is None:
            log("differs %s (%s): no civ64 frame at %.3f s" % (feature, what, at))
            continue
        cf = dump / ("frame-%05d.bmp" % seen[mine[-1][1]])
        hf = BUILD / "frames" / ("p4-" + opt.get("--rows", name)) / ("stable-%05d.bmp" % int(hn))
        px, pal = compare(hf, cf) if hf.exists() else (-1, -1)
        log("differs %s (%s): civ64 frame %s at %.3f s: %d pixels, %d palette entries differ" %
            (feature, what, cf.stem, at, px, pal))
        pairs += [str(hf), str(cf)]
    if pairs:
        r = subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("sheet.py")),
                            str(out / "differs.png"), "2"] + pairs, capture_output=True, text=True)
        log("differs.png: headless (left) and civ64 (right), %d pairs" % (len(pairs) // 2))
    (out / "result.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
