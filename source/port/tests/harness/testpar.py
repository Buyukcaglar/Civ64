"""testpar.py - unit CY: test.cmd's sections at the same time, and build.cmd all
(claude/port/docs/ext-CY-record.md).

    C:/Python314/python -B testpar.py sections TEST.CMD VARIANT LOGDIR   (test.cmd's default mode)
    C:/Python314/python -B testpar.py check TEST.CMD                     (test.cmd serial: the list)
    C:/Python314/python -B testpar.py list TEST.CMD                      (print the sections)
    C:/Python314/python -B testpar.py build-all BUILD.CMD                (build.cmd all)
    python3 -B testpar.py sections TEST-MAC.SH VARIANT LOGDIR            (test-mac.sh, unit MAC0)

Unit MAC0 (macOS): a TEST file ending in .sh is test-mac.sh's form of the same list: the lines
    # @section NAME [after=NAME,...] [cpu=N] [est=SECONDS]
the functions sec_NAME() { ... }, LF line endings, and each section run as `bash TEST-MAC.SH --section
NAME VARIANT` in its own process group (killed as a group).

The sections.  test.cmd names its sections in their sequential order, one line each (at the start
of the line, CRLF line endings):
    rem @section NAME [after=NAME,NAME,...] [cpu=N] [est=SECONDS]
and holds each section's commands under the label :sec_NAME, ended by `goto :eof`.  after= names
the sections whose outputs this one reads or whose files it shares (they must come earlier in the
list; after=* means every earlier section); cpu=N is the number of processes the section runs at
once (default 1); est= its expected time, used only to choose the start order until LOGDIR/times.txt
of an earlier run gives the measured times.  check verifies the list (names, after=, the labels,
the CRLF line endings that cmd's label search needs) and prints one TEST_ERROR line per problem;
its exit status is their number.

sections runs every section as `cmd /d /s /c ""TEST.CMD" --section NAME VARIANT"` with CIV_TESTPAR=1
(tests/harness/ext_p0.py then writes the files the P0 runners share only when they change, by a
rename), at most CIV_TEST_BUDGET processes at a time by the sections' cpu= counts (default three
quarters of the logical processors, 12 of 16; 20 before 2026-10-29), a section only after those of its
after= have ended (a section whose cpu= exceeds the budget runs alone), the longest remaining chain first
(est=, or the times of the previous run).  Each section writes its output to LOGDIR/NAME.log and
ends with the line `@@CY_END NAME FAILED` (its failure count, also its exit status); the logs are
printed unchanged, without that line, in the list order as soon as a section and all before it
have ended.  A section that ends without that line, or with another status, counts one failure and
gets a TEST_ERROR line.  Then one line TEST_SECTIONS with the counts and the wall time; the exit
status is the sum of the sections' failures (test.cmd adds it to its FAILED count).  The start, end
and time of every section go to LOGDIR/times.txt.

sections and build-all first lower their own priority to below normal (Windows; nice 10 elsewhere), which
every process they start inherits (cmd, python, civ_harness, cl, link), so a run leaves the desktop its share
of the processors (the user's direction of 2026-10-29: the runs held the machine at 99 %).  CIV_PRIORITY=normal
keeps the caller's priority.

build-all runs `BUILD.CMD checked --nogen`, `BUILD.CMD checked noobs --nogen` and `BUILD.CMD --nogen`
at the same time (each variant into its own build/x64 and build/obj directories, with its own log
names; build.cmd ran the generation steps before), writes their outputs to
build/build-all-<variant>.log, prints them in that order and one line BUILD_ALL with the times; the
exit status is the number of variants that failed.
"""
import os
import re
import subprocess
import sys
import time

NAME = re.compile(r"^[A-Za-z0-9_]+$")
END = re.compile(rb"@@CY_END (\S+) (-?\d+)\r?\n?\Z")
DEFAULT_EST = 60.0


class Section:
    def __init__(self, index, name, after, cpu, est):
        self.index = index
        self.name = name
        self.after = after          # names of earlier sections
        self.cpu = cpu
        self.est = est
        self.proc = None
        self.log = None
        self.start = None
        self.end = None
        self.failed = None
        self.text = b""


def read_lines(path):
    with open(path, "rb") as f:
        data = f.read()
    return data, data.decode("latin-1").split("\n")


def parse(cmd):
    """(sections, problems) of TEST.CMD's section list"""
    data, lines = read_lines(cmd)
    problems = []
    base = os.path.basename(cmd)
    sh = cmd.endswith(".sh")       # unit MAC0: test-mac.sh's form
    bare = data.count(b"\n") - data.count(b"\r\n")
    if bare and not sh:
        problems.append("%s has %d lines without CRLF (cmd's label search needs CRLF line endings)"
                        % (base, bare))
    labels = {}
    for ln in lines:
        m = (re.match(r"^sec_([A-Za-z0-9_]+)\(\)\s*\{", ln) if sh else
             re.match(r"^:sec_(\S+)\s*$", ln.rstrip("\r"), re.I))
        if m:
            labels[m.group(1).lower()] = labels.get(m.group(1).lower(), 0) + 1
    sections = []
    seen = {}
    for n, ln in enumerate(lines, 1):
        ln = ln.rstrip("\r")
        if not ln.lower().startswith("# @section " if sh else "rem @section "):
            continue
        w = ln.split()[2:]
        if not w or not NAME.match(w[0]):
            problems.append("%s:%d: no section name ([A-Za-z0-9_]+)" % (base, n))
            continue
        name = w[0]
        if name.lower() in seen:
            problems.append("%s:%d: section %s listed twice" % (base, n, name))
            continue
        after, cpu, est = [], 1, None
        for tok in w[1:]:
            key, _eq, val = tok.partition("=")
            try:
                if key == "after" and val == "*":
                    after = [s.name for s in sections]
                elif key == "after" and val:
                    after = val.split(",")
                    for a in after:
                        if a.lower() not in seen:
                            problems.append("%s:%d: %s after=%s: no earlier section %s"
                                            % (base, n, name, val, a))
                    after = [seen[a.lower()].name for a in after if a.lower() in seen]
                elif key == "cpu":
                    cpu = int(val)
                    if cpu < 1:
                        raise ValueError
                elif key == "est":
                    est = float(val)
                    if est < 0:
                        raise ValueError
                else:
                    raise ValueError
            except ValueError:
                problems.append("%s:%d: %s: %s is not after=..., cpu=N or est=SECONDS"
                                % (base, n, name, tok))
        if labels.get(name.lower(), 0) != 1:
            problems.append("%s:%d: section %s needs exactly one label %s (has %d)"
                            % (base, n, name, ("sec_%s() {" if sh else ":sec_%s") % name,
                               labels.get(name.lower(), 0)))
        s = Section(len(sections), name, after, cpu, est)
        sections.append(s)
        seen[name.lower()] = s
    if not sections:
        problems.append("%s lists no sections (rem @section NAME ...)" % base)
    return sections, problems


def history(logdir):
    """{name: seconds} from the previous run's times.txt"""
    out = {}
    try:
        with open(os.path.join(logdir, "times.txt"), encoding="utf-8") as f:
            for line in f:
                w = line.split()
                if len(w) >= 5 and not line.startswith("#") and w[0] != "wall":
                    out[w[0]] = float(w[3])
    except (OSError, ValueError):
        pass
    return out


def chains(sections, times):
    """the longest chain of expected times from each section to the end (its priority)"""
    dur = {s.name: times.get(s.name, s.est if s.est is not None else DEFAULT_EST) for s in sections}
    after_me = {s.name: [] for s in sections}
    for s in sections:
        for a in s.after:
            after_me[a].append(s.name)
    cp = {}
    for s in reversed(sections):
        cp[s.name] = dur[s.name] + max([cp[d] for d in after_me[s.name]] or [0.0])
    return cp


def kill(proc):
    if sys.platform == "darwin":   # unit MAC0: the section's process group
        try:
            os.killpg(proc.pid, 9)
        except OSError:
            pass
        return
    subprocess.run(["taskkill", "/T", "/F", "/PID", str(proc.pid)], capture_output=True)


def out(data):
    sys.stdout.buffer.write(data)
    sys.stdout.buffer.flush()


def lower_priority():
    """The run at below-normal priority, inherited by its processes (see above); CIV_PRIORITY=normal: unchanged."""
    if os.environ.get("CIV_PRIORITY", "").lower() == "normal":
        return
    try:
        if sys.platform == "win32":
            import ctypes
            k = ctypes.windll.kernel32
            k.GetCurrentProcess.restype = ctypes.c_void_p
            k.SetPriorityClass.argtypes = (ctypes.c_void_p, ctypes.c_uint32)
            k.SetPriorityClass(k.GetCurrentProcess(), 0x00004000)    # BELOW_NORMAL_PRIORITY_CLASS
        else:
            os.nice(10)
    except (OSError, AttributeError):
        pass


def run_sections(cmd, variant, logdir):
    sections, problems = parse(cmd)
    if problems:
        for p in problems:
            out(("TEST_ERROR=testpar: %s\r\n" % p).encode("latin-1"))
        return len(problems)
    os.makedirs(logdir, exist_ok=True)
    for f in os.listdir(logdir):
        if f.endswith(".log"):
            os.remove(os.path.join(logdir, f))
    budget = int(os.environ.get("CIV_TEST_BUDGET") or max(1, (os.cpu_count() or 4) * 3 // 4))
    lower_priority()
    cp = chains(sections, history(logdir))
    env = dict(os.environ, CIV_TESTPAR="1")
    comspec = os.environ.get("ComSpec", "cmd.exe")
    t0 = time.monotonic()
    pending = list(sections)
    running = []
    used = 0
    total = 0
    bad = []
    nxt = 0                    # the next section to print
    try:
        while pending or running:
            done = {s.name for s in sections if s.end is not None}
            ready = sorted((s for s in pending if all(a in done for a in s.after)),
                           key=lambda s: (-cp[s.name], s.index))
            for s in ready:
                if running and used + s.cpu > budget:
                    continue
                s.log = os.path.join(logdir, s.name + ".log")
                f = open(s.log, "wb")
                if cmd.endswith(".sh"):   # unit MAC0
                    s.proc = subprocess.Popen(["bash", cmd, "--section", s.name, variant], stdout=f,
                                              stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env,
                                              start_new_session=True)
                else:
                    s.proc = subprocess.Popen('"%s" /d /s /c ""%s" --section %s %s"' % (
                        comspec, cmd, s.name, variant), stdout=f, stderr=subprocess.STDOUT,
                        stdin=subprocess.DEVNULL, env=env)
                f.close()
                s.start = time.monotonic() - t0
                pending.remove(s)
                running.append(s)
                used += s.cpu
            time.sleep(0.2)
            for s in list(running):
                rc = s.proc.poll()
                if rc is None:
                    continue
                s.end = time.monotonic() - t0
                running.remove(s)
                used -= s.cpu
                with open(s.log, "rb") as f:
                    data = f.read()
                m = END.search(data)
                if m and m.group(1).decode("latin-1") == s.name and int(m.group(2)) == rc and rc >= 0:
                    s.failed = rc
                    s.text = data[:m.start()]
                else:
                    s.failed = (rc if 0 < rc < 65536 else 0) + 1
                    s.text = data + ("TEST_ERROR=testpar: section %s ended with status %d without its "
                                     "end line\r\n" % (s.name, rc)).encode("latin-1")
                total += s.failed
                if s.failed:
                    bad.append("%s(%d)" % (s.name, s.failed))
            while nxt < len(sections) and sections[nxt].end is not None:
                out(sections[nxt].text)
                nxt += 1
    finally:
        for s in running:
            kill(s.proc)
    wall = time.monotonic() - t0
    with open(os.path.join(logdir, "times.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# testpar.py %s, budget %d, %s: section start end seconds failed (seconds from "
                "the start)\n" % (variant, budget, time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime())))
        for s in sections:
            f.write("%s %.1f %.1f %.1f %d\n" % (s.name, s.start, s.end, s.end - s.start, s.failed))
        f.write("wall %.1f\n" % wall)
    out(("TEST_SECTIONS %d parallel, budget %d, wall %.1f s, failed %d%s (logs and times: %s)\r\n" % (
        len(sections), budget, wall, total, (": " + ", ".join(bad)) if bad else "", logdir)
        ).encode("latin-1"))
    return total


def build_all(cmd):
    b = os.path.join(os.path.dirname(os.path.abspath(cmd)), "build")
    comspec = os.environ.get("ComSpec", "cmd.exe")
    jobs = []
    lower_priority()
    t0 = time.monotonic()
    for variant, args in (("Checked", "checked"), ("CheckedNoObs", "checked noobs"), ("Release", "")):
        log = os.path.join(b, "build-all-%s.log" % variant)
        f = open(log, "wb")
        # `call`: cmd /c running a batch file directly can return 0 after the batch's `exit /b 1` from inside a
        # parenthesized block (a C99 parse failure of 2026-11-03 reported exit 0); the BUILD_ERROR line counts too
        p = subprocess.Popen('"%s" /d /s /c "call "%s" %s --nogen"' % (comspec, cmd, args), stdout=f,
                             stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        f.close()
        jobs.append([variant, log, p, None])
    try:
        while any(j[3] is None for j in jobs):
            time.sleep(0.5)
            for j in jobs:
                if j[3] is None and j[2].poll() is not None:
                    j[3] = time.monotonic() - t0
    finally:
        for j in jobs:
            if j[2].poll() is None:
                kill(j[2])
    failed = 0
    for variant, log, p, secs in jobs:
        with open(log, "rb") as f:
            text = f.read()
        out(text)
        failed += 1 if p.returncode != 0 or b"BUILD_ERROR=" in text else 0
    out(("BUILD_ALL %s; wall %.1f s\r\n" % (", ".join(
        "%s exit %d %.1f s" % (j[0], j[2].returncode, j[3]) for j in jobs),
        time.monotonic() - t0)).encode("latin-1"))
    return failed


def main(argv):
    if sys.platform == "darwin":   # unit MAC0: test-mac.sh's disk guard stops a run with SIGTERM; kill the sections
        import signal
        signal.signal(signal.SIGTERM, lambda signum, frame: sys.exit(128 + signum))
    if len(argv) == 5 and argv[1] == "sections":
        return min(run_sections(argv[2], argv[3], argv[4]), 255000)
    if len(argv) == 3 and argv[1] in ("check", "list"):
        sections, problems = parse(argv[2])
        if argv[1] == "list":
            for s in sections:
                print("%-16s after=%s cpu=%d est=%s" % (s.name, ",".join(s.after) or "-", s.cpu,
                                                        "-" if s.est is None else "%g" % s.est))
        for p in problems:
            print("TEST_ERROR=testpar: %s" % p)
        return len(problems)
    if len(argv) == 3 and argv[1] == "build-all":
        return build_all(argv[2])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
