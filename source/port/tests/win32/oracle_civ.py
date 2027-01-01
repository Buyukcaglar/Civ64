"""Phase-7 oracle runs: the original civ.exe of a prepared oracle copy, under OTVDM.

Usage (C:/Python314/python -B):
    oracle_civ.py SESSION_DIR LABEL STEPS_FILE

SESSION_DIR is a folder made by scripts/Prepare-OriginalOracle.ps1 (work/oracle/...); its
oracle-manifest.json names the launcher (OTVDM) and the copied civ.exe.  The run starts only that
civ.exe, through that launcher, with the copy's CIVWIN folder as the working directory.  Steps
(one per line, '#' comments), times in seconds after the launch:
    at T shot NAME           PrintWindow captures of every visible window of the run (PNG)
    at T focus               log the GUI thread's focus and active windows (GetGUIThreadInfo)
    at T key VK [SCAN]       WM_KEYDOWN, then WM_KEYUP 50 ms later, to the focus window
    at T char CODE           WM_CHAR to the focus window
    at T dlgfile NAME        the file dialog's name field (WM_SETTEXT to COMMDLG edt1), then OK
    at T command ID TITLE    WM_COMMAND ID (a menu item's command) to the window whose text has TITLE
    at T click X Y [TITLE]   WM_LBUTTONDOWN/UP at client X,Y of the visible window whose text
                             contains TITLE (default: the largest visible window)
    at T end                 stop the run (the processes the launcher started are ended)
Outputs go to claude/port/build/oracle/LABEL/: the captures, log.txt.  Input goes only to the
run's own windows; the captures are of those windows only.  Every result is "original under
OTVDM on Windows 11", never Windows 3.1 evidence.
"""
import ctypes
import ctypes.wintypes as wt
import json
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

PORT = Path(__file__).resolve().parents[2]
user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
WNDENUMPROC = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
user32.EnumWindows.argtypes = [WNDENUMPROC, wt.LPARAM]
user32.GetWindowThreadProcessId.argtypes = [wt.HWND, ctypes.POINTER(wt.DWORD)]
user32.GetClassNameW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
user32.GetWindowTextW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
user32.IsWindowVisible.argtypes = [wt.HWND]
user32.GetWindowRect.argtypes = [wt.HWND, ctypes.POINTER(wt.RECT)]
user32.GetClientRect.argtypes = [wt.HWND, ctypes.POINTER(wt.RECT)]
user32.ClientToScreen.argtypes = [wt.HWND, ctypes.POINTER(wt.POINT)]
user32.PostMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
user32.PrintWindow.argtypes = [wt.HWND, wt.HDC, wt.UINT]
user32.GetDC.argtypes = [wt.HWND]
user32.GetDC.restype = wt.HDC
user32.ReleaseDC.argtypes = [wt.HWND, wt.HDC]
gdi32.CreateCompatibleDC.argtypes = [wt.HDC]
gdi32.CreateCompatibleDC.restype = wt.HDC
gdi32.CreateDIBSection.argtypes = [wt.HDC, ctypes.c_void_p, wt.UINT, ctypes.POINTER(ctypes.c_void_p),
                                   wt.HANDLE, wt.DWORD]
gdi32.CreateDIBSection.restype = wt.HBITMAP
gdi32.SelectObject.argtypes = [wt.HDC, wt.HGDIOBJ]
gdi32.SelectObject.restype = wt.HGDIOBJ
gdi32.DeleteObject.argtypes = [wt.HGDIOBJ]
gdi32.DeleteDC.argtypes = [wt.HDC]


class GUITHREADINFO(ctypes.Structure):
    _fields_ = [("cbSize", wt.DWORD), ("flags", wt.DWORD), ("hwndActive", wt.HWND),
                ("hwndFocus", wt.HWND), ("hwndCapture", wt.HWND), ("hwndMenuOwner", wt.HWND),
                ("hwndMoveSize", wt.HWND), ("hwndCaret", wt.HWND), ("rcCaret", wt.RECT)]


user32.GetGUIThreadInfo.argtypes = [wt.DWORD, ctypes.POINTER(GUITHREADINFO)]
user32.GetDlgItem.argtypes = [wt.HWND, ctypes.c_int]
user32.GetDlgItem.restype = wt.HWND
user32.SendMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, ctypes.c_void_p]
user32.SendMessageW.restype = ctypes.c_ssize_t


def pids_tree(root):
    """the launcher process and its children (Toolhelp snapshot)"""
    class PE(ctypes.Structure):
        _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ProcessID", wt.DWORD),
                    ("th32DefaultHeapID", ctypes.c_void_p), ("th32ModuleID", wt.DWORD),
                    ("cntThreads", wt.DWORD), ("th32ParentProcessID", wt.DWORD),
                    ("pcPriClassBase", ctypes.c_long), ("dwFlags", wt.DWORD), ("szExeFile", ctypes.c_wchar * 260)]
    kernel32.CreateToolhelp32Snapshot.restype = wt.HANDLE
    snap = kernel32.CreateToolhelp32Snapshot(2, 0)
    pe = PE()
    pe.dwSize = ctypes.sizeof(PE)
    parent = {}
    ok = kernel32.Process32FirstW(snap, ctypes.byref(pe))
    while ok:
        parent[pe.th32ProcessID] = pe.th32ParentProcessID
        ok = kernel32.Process32NextW(snap, ctypes.byref(pe))
    kernel32.CloseHandle(snap)
    out = {root}
    grew = True
    while grew:
        grew = False
        for p, pp in parent.items():
            if pp in out and p not in out:
                out.add(p)
                grew = True
    return out


def windows(pids):
    out = []

    def cb(h, _):
        p = wt.DWORD()
        tid = user32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value in pids and user32.IsWindowVisible(h):
            out.append((h, tid))
        return True
    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return out


def text(h):
    b = ctypes.create_unicode_buffer(256)
    user32.GetWindowTextW(h, b, 256)
    return b.value


def cls(h):
    b = ctypes.create_unicode_buffer(64)
    user32.GetClassNameW(h, b, 64)
    return b.value


def capture(h, path):
    """PrintWindow (full content) of one window into a PNG; returns its size"""
    r = wt.RECT()
    user32.GetWindowRect(h, ctypes.byref(r))
    w, hh = r.right - r.left, r.bottom - r.top
    if w <= 0 or hh <= 0:
        return None
    bmi = struct.pack("<IiiHHIIiiII", 40, w, -hh, 1, 32, 0, 0, 0, 0, 0, 0)
    bits = ctypes.c_void_p()
    sdc = user32.GetDC(None)
    dc = gdi32.CreateCompatibleDC(sdc)
    bmp = gdi32.CreateDIBSection(dc, bmi, 0, ctypes.byref(bits), None, 0)
    old = gdi32.SelectObject(dc, bmp)
    user32.PrintWindow(h, dc, 2)
    raw = ctypes.string_at(bits, w * hh * 4)
    gdi32.SelectObject(dc, old)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(dc)
    user32.ReleaseDC(None, sdc)
    rows = []
    for y in range(hh):
        line = raw[y * w * 4:(y + 1) * w * 4]
        rgb = bytearray(w * 3)
        rgb[0::3] = line[2::4]
        rgb[1::3] = line[1::4]
        rgb[2::3] = line[0::4]
        rows.append(b"\x00" + bytes(rgb))

    def chunk(t, d):
        c = t + d
        return struct.pack(">I", len(d)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, hh, 8, 2, 0, 0, 0)) +
                           chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) + chunk(b"IEND", b""))
    return w, hh


def main():
    session, label, steps_file = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
    man = json.loads(session.joinpath("oracle-manifest.json").read_text(encoding="utf-8-sig"))
    launcher = man["launcher"]["path"]
    exe = man["executable"]
    cwd = man["runtime_directory"]
    out = PORT / "build" / "oracle" / label
    out.mkdir(parents=True, exist_ok=True)
    steps = []
    for line in steps_file.read_text(encoding="ascii").splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            f = line.split()
            steps.append((float(f[1]), f[2], f[3:]))
    steps.sort(key=lambda s: s[0])
    log = []

    def note(s):
        log.append("%8.3f %s" % (time.perf_counter() - t0, s))

    t0 = time.perf_counter()
    proc = subprocess.Popen([launcher, exe], cwd=cwd)
    note("launched %s %s (cwd %s) pid %d" % (launcher, exe, cwd, proc.pid))
    focus = None
    try:
        for at, what, a in steps:
            while time.perf_counter() - t0 < at:
                time.sleep(0.01)
            pids = pids_tree(proc.pid)
            wins = windows(pids)
            tids = sorted({t for _, t in wins})
            gi = GUITHREADINFO()
            gi.cbSize = ctypes.sizeof(GUITHREADINFO)
            focus = None
            for t in tids:
                if user32.GetGUIThreadInfo(t, ctypes.byref(gi)) and gi.hwndFocus:
                    focus = gi.hwndFocus
                    active = gi.hwndActive
            if what == "end":
                break
            if what == "waittitle":
                # until the title menu (a 212x131 game dialog with the focus on its OK button) has
                # been shown for a second; the step clock then reads T
                seen = None
                while time.perf_counter() - t0 < at + 60.0:
                    ok = False
                    for h, t in windows(pids_tree(proc.pid)):
                        r = wt.RECT()
                        user32.GetWindowRect(h, ctypes.byref(r))
                        if (r.right - r.left, r.bottom - r.top) == (212, 131):
                            ok = True
                    seen = (seen or time.perf_counter()) if ok else None
                    if seen and time.perf_counter() - seen >= 1.0:
                        break
                    time.sleep(0.05)
                note("waittitle: %s" % ("title menu shown" if seen else "no title menu"))
                t0 = time.perf_counter() - at
                continue
            if what == "focus":
                for h, t in wins:
                    r = wt.RECT()
                    user32.GetWindowRect(h, ctypes.byref(r))
                    note("window %#x %s '%s' %d,%d,%d,%d thread %d" % (h, cls(h), text(h), r.left, r.top, r.right, r.bottom, t))
                note("focus %s (%s '%s'), active %s" % (
                    hex(focus) if focus else None, cls(focus) if focus else "", text(focus) if focus else "",
                    hex(active) if focus else None))
            elif what == "shot":
                for k, (h, t) in enumerate(wins):
                    p = out / ("%s-%d.png" % (a[0], k))
                    size = capture(h, p)
                    note("shot %s: %s '%s' %s" % (p.name, cls(h), text(h), size))
            elif what in ("key", "char"):
                if not focus:
                    note("%s: no focus window" % what)
                    continue
                if what == "key":
                    vk = int(a[0], 16)
                    scan = int(a[1], 16) if len(a) > 1 else 0
                    user32.PostMessageW(focus, 0x100, vk, 1 | (scan << 16))
                    time.sleep(0.05)
                    user32.PostMessageW(focus, 0x101, vk, 0xC0000001 | (scan << 16))
                else:
                    user32.PostMessageW(focus, 0x102, int(a[0], 16), 1)
                note("%s %s to %#x (%s '%s')" % (what, " ".join(a), focus, cls(focus), text(focus)))
            elif what == "dlgfile":
                # the run's file dialog: the visible window with a file-name edit (COMMDLG edt1,
                # 0x480); its text by WM_SETTEXT sent to the edit, then OK (BM_CLICK on IDOK)
                done = False
                for h, _ in wins:
                    e = user32.GetDlgItem(h, 0x480)
                    if e:
                        user32.SendMessageW(e, 0x000C, 0, ctypes.c_wchar_p(a[0]))
                        user32.PostMessageW(user32.GetDlgItem(h, 1), 0x00F5, 0, 0)
                        note("dlgfile %s in %#x '%s'" % (a[0], h, text(h)))
                        done = True
                        break
                if not done:
                    note("dlgfile: no file dialog among %s" % ["%s '%s'" % (cls(h), text(h)) for h, _ in wins])
            elif what == "command":
                # WM_COMMAND ID to the run's visible window whose text contains TITLE: what choosing
                # that menu item sends
                cand = [h for h, _ in wins if a[1] in text(h)]
                if cand:
                    user32.PostMessageW(cand[0], 0x0111, int(a[0]), 0)
                    note("command %s to %#x '%s'" % (a[0], cand[0], text(cand[0])))
                else:
                    note("command: no window '%s'" % a[1])
            elif what == "click":
                x, y = int(a[0]), int(a[1])
                cand = [h for h, _ in wins if len(a) < 3 or a[2] in text(h)]
                if not cand:
                    note("click: no window")
                    continue
                h = cand[0]
                lp = (y << 16) | x
                user32.PostMessageW(h, 0x201, 1, lp)
                time.sleep(0.05)
                user32.PostMessageW(h, 0x202, 0, lp)
                note("click %d,%d in %#x '%s'" % (x, y, h, text(h)))
    finally:
        for p in sorted(pids_tree(proc.pid), reverse=True):
            subprocess.run(["taskkill", "/PID", str(p), "/F"], capture_output=True)
        note("run ended (launcher tree stopped)")
        (out / "log.txt").write_text("\n".join(log) + "\n", encoding="utf-8")
        print("\n".join(log))


if __name__ == "__main__":
    main()
