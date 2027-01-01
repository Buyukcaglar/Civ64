"""ext_bs.py - the harness tests of the Birth synchronisation BS (extension BS, docs/verify/BRIEF-bs.md 5.2).

    C:/Python314/python -B ext_bs.py assets [VARIANT] [--exe HARNESS] [--root DIR] [--port DIR]
    C:/Python314/python -B ext_bs.py mirror [VARIANT] [--exe HARNESS] [--root DIR] [--port DIR]

assets (BS1, test 1): p4-birth's start (Start a New Game, Enter at 22 s) through the Windows Birth's end, once
without and once with --bs-check 1.  The checked run's bs.log must show every Birth picture 'CvPc' 128..135
read by GR_PicRead with the store's pixels and colour table, each port bitmap of GR_PortDataToBitmap with
the picture's pixels, and the 44 captions of DrawTextInRect equal to the store's 'STR#' 139 strings, with no
mismatch; bs-assets.log the store's status OK.  P0: the checked run's core outputs (run.log's frame, snapshot
and result lines, events.log, the final snapshot) equal the unchecked run's.

mirror (BS2, test 2): the same start and one EARTH start with --bs-mirror 1 (see pbs_check.h): every
attributable core present of the Windows Birth equal to the replica, with each picture, text and fade
level covered; P0 as above.

Under CheckedNoObs both options exit 2 naming the option.  VARIANT defaults to Checked.  --exe names the
harness (default build/x64/VARIANT/civ_harness.exe); --root the directory that receives the runs, outputs
and scripts (default build: build/run/bs-*, build/harness/VARIANT/bs, build/bs/scripts); --port the port
directory whose build/gamedata and build/cache are read (default: this file's port).  The game data is read
only.  Prints EXT_BS_OK or EXT_BS_FAILED=n.
"""
import concurrent.futures
import pathlib
import re
import shutil
import subprocess
import sys
import hostbin  # noqa: E402  (unit MAC0: the programs' place per host)

HERE = pathlib.Path(__file__).resolve().parent
PORT = HERE.parents[1]
BUILD = PORT / "build"
MS = 200000                                # the Birth ends at about 198.2 s (DestroySequencePlayer)
BIRTH = "# ext_bs (p4-birth's start): Start a New Game (preselected: Enter), no key\nhwnd 2004\nat 22000 char 0D\n"
# p4-earth's start (scenarios.py sc_earth): Play on EARTH, the Birth skipped by Enter after the world's creation
EARTH = ("# ext_bs (p4-earth's start): Play on EARTH ('p', Enter), the Birth skipped by Enter at 26 s\n"
         "hwnd 2004\nat 22000 char 70\nat 22500 char 0D\nhwnd 0\nat 26000 keydown 0D 1C 0D\nat 26050 keyup 0D 1C\n")
MS_SCRIPT = {"birth": MS, "earth": 60000}
PICS = list(range(128, 136))
TEXTS = 44
FADES = 16
LEVELS = 41

failed = 0


def check(ok, what):
    global failed
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failed += 1
    return ok


class Paths:
    def __init__(self, variant, exe, root):
        self.variant = variant
        self.exe = pathlib.Path(exe) if exe else hostbin.program(BUILD, variant, "civ_harness")
        if root:
            base = pathlib.Path(root)
            self.run = base / "run"
            self.out = base / "out" / variant
            self.scripts = base / "scripts"
        else:
            self.run = BUILD / "run"
            self.out = BUILD / "harness" / variant / "bs"
            self.scripts = BUILD / "bs" / "scripts"

    def outdir(self, name):
        return self.out / name


def execute(paths, name, script, opts):
    r = paths.run / ("bs-" + paths.variant + "-" + name)
    out = paths.outdir(name)
    for d in (r, out):
        if d.exists():
            shutil.rmtree(d)
    out.parent.mkdir(parents=True, exist_ok=True)
    r.parent.mkdir(parents=True, exist_ok=True)
    args = [str(paths.exe), "--gamedata", str(BUILD / "gamedata"), "--run", str(r), "--out", str(out),
            "--datetime", "1992-01-01 12:00:00", "--core", "game", "--max-steps", "900000000",
            "--max-virtual-ms", str(MS_SCRIPT[script]), "--script", str(paths.scripts / (script + ".script")),
            "--oob-allowlist", str(BUILD / "cache" / "oob-allowlist.txt"),
            "--checkpoint", "mz=1220:0256"] + opts
    p = subprocess.run(args, capture_output=True, text=True, errors="replace")
    (out.parent / (name + ".console.txt")).write_text(p.stdout + p.stderr, encoding="utf-8")
    shutil.rmtree(r, ignore_errors=True)
    return name, p.returncode, p.stdout


def lines(path, prefix=None):
    if not path.is_file():
        return None
    ls = path.read_text(encoding="utf-8", errors="replace").splitlines()
    return [l for l in ls if prefix is None or l.startswith(prefix)]


def core_outputs(out):
    run = lines(out / "run.log")
    ev = lines(out / "events.log")
    if run is None or ev is None:
        return None
    return [l for l in run if l.startswith(("frame ", "snapshot ", "result ", "checkpoint "))], ev


def summary(stdout):
    m = [l for l in stdout.splitlines() if l.startswith("HARNESS ")]
    return m[-1] if m else ""


def write_scripts(paths):
    paths.scripts.mkdir(parents=True, exist_ok=True)
    (paths.scripts / "birth.script").write_text(BIRTH, encoding="ascii")
    (paths.scripts / "earth.script").write_text(EARTH, encoding="ascii")


def check_mirror(paths, name, full):
    """bs.log of a --bs-mirror 1 run: the replica started at the Birth's start, ended with the movie,
    every compared present equal (client, palette, RGB); full: the whole Birth's coverage"""
    bl = lines(paths.outdir(name) / "bs.log")
    if not check(bl is not None, "%s: bs.log written" % name):
        return
    for l in [l for l in bl if l.startswith("bs mirror ") and any(w in l for w in ("MISMATCH", " off:", "lost", "behind", "stopped"))][:10]:
        print("  " + l)
    st = [l for l in bl if l.startswith("bs mirror start ")]
    check(len(st) == 1 and " frame 1000 items 78 client 512x320 " in st[0],
          "%s: the replica started at the Birth's start, frame 1000, 78 items (%s)" % (name, st[0] if st else "none"))
    check(any(l.startswith("bs mirror end ") and "DestroySequencePlayer" in l for l in bl),
          "%s: the mirror ended with the movie (DestroySequencePlayer)" % name)
    end = [l for l in bl if l.startswith("end bs mirror ")]
    m = re.match(r"end bs mirror presents (\d+) compared (\d+) equal (\d+) mismatches (\d+) client (\d+) palette (\d+) "
                 r"rgb (\d+) rgb_compared (\d+) unattributed (\d+) behind (\d+) pictures (\d+) texts (\d+) "
                 r"fades_complete (\d+) levels (\d+)$", end[-1]) if end else None
    if not check(m is not None, "%s: the end line (%s)" % (name, end[-1] if end else "none")):
        return
    v = [int(g) for g in m.groups()]
    presents, compared, equal, mism, _, _, _, rgbc, unattr, behind, pics, texts, fades, levels = v
    check(mism == 0 and compared > 0 and equal == compared and rgbc == compared and behind == 0,
          "%s: every compared present equal (%d of %d presents compared, %d equal, RGB %d, %d unattributed)" % (
              name, compared, presents, equal, rgbc, unattr))
    if full:
        check(pics == len(PICS) and texts == TEXTS and fades == FADES and levels == FADES * LEVELS,
              "%s: coverage: pictures %d of 8, texts %d of 44, fades %d of 16 with every level (%d of %d)" % (
                  name, pics, texts, fades, levels, FADES * LEVELS))


def check_p0(paths, ref, run, stdout):
    a = core_outputs(paths.outdir(ref[0]))
    b = core_outputs(paths.outdir(run))
    check(a is not None and b is not None and a == b,
          "P0: %s's run.log frame/snapshot/result lines and events.log equal %s's (%s frames)" % (
              run, ref[0], len(a[0]) if a else "-"))
    check(summary(stdout) == summary(ref[1]) and summary(stdout) != "",
          "P0: %s's summary line equals %s's (%s)" % (run, ref[0], summary(stdout)[:90]))


def check_assets(paths, name):
    out = paths.outdir(name)
    al = lines(out / "bs-assets.log") or []
    check(len(al) >= 1 and al[0].startswith("bs_assets status ok "), "assets: bs-assets.log status ok (%s)" % (
        al[0] if al else "missing"))
    check(len([l for l in al if l.startswith("bs_assets pic ")]) == len(PICS) and
          any(l.startswith("bs_assets texts ") for l in al), "assets: the store lists 8 pictures and the texts")
    bl = lines(out / "bs.log")
    if not check(bl is not None, "assets: bs.log written"):
        return
    end = [l for l in bl if l.startswith("end bs checks")]
    m = re.match(r"end bs checks pics (\d+) bitmaps (\d+) texts (\d+) other_texts \d+ mismatches (\d+)", end[-1]) if end else None
    check(m is not None and int(m.group(4)) == 0, "assets: no mismatch (%s)" % (end[-1] if end else "no end line"))
    bad = [l for l in bl if "MISMATCH" in l]
    for l in bad[:10]:
        print("  " + l)
    pics = {}
    for l in bl:
        mm = re.match(r"bs pic (\d+) .* ok$", l)
        if mm:
            pics[int(mm.group(1))] = pics.get(int(mm.group(1)), 0) + 1
    check(all(pics.get(i, 0) >= 1 for i in PICS), "assets: every picture 128..135 read and equal (%s)" % (
        ", ".join("%d x%d" % (i, pics.get(i, 0)) for i in PICS)))
    bmps = len([l for l in bl if re.match(r"bs bitmap \d+ .* ok$", l)])
    check(m is not None and bmps == int(m.group(1)) and bmps >= len(PICS),
          "assets: each read's port bitmap equal (%d of %s)" % (bmps, m.group(1) if m else "-"))
    idx = set()
    for l in bl:
        mm = re.match(r"bs text frame -?\d+ list 139 index (\d+) len \d+ ok$", l)
        if mm:
            idx.add(int(mm.group(1)))
    check(idx == set(range(1, TEXTS + 1)) and m is not None and int(m.group(3)) == TEXTS,
          "assets: the 44 captions drawn equal the store's (%d distinct, %s drawn)" % (
              len(idx), m.group(3) if m else "-"))


def noobs(paths, opt):
    r = paths.run / ("bs-noobs-" + opt.strip("-"))
    out = paths.outdir("noobs-" + opt.strip("-"))
    for d in (r, out):
        if d.exists():
            shutil.rmtree(d)
    p = subprocess.run([str(paths.exe), "--gamedata", str(BUILD / "gamedata"), "--run", str(r), "--out",
                        str(out), "--core", "game", opt, "1"], capture_output=True, text=True, errors="replace")
    check(p.returncode == 2 and opt in p.stderr and "CIV_OBSERVER 0" in p.stderr,
          "CheckedNoObs: %s 1 exits 2 naming the option (exit %d: %s)" % (opt, p.returncode, p.stderr.strip()[:120]))


def main():
    args = sys.argv[1:]
    exe = root = None
    if "--exe" in args:
        i = args.index("--exe")
        exe = args[i + 1]
        del args[i:i + 2]
    if "--port" in args:
        global PORT, BUILD
        i = args.index("--port")
        PORT = pathlib.Path(args[i + 1])
        BUILD = PORT / "build"
        del args[i:i + 2]
    if "--root" in args:
        i = args.index("--root")
        root = args[i + 1]
        del args[i:i + 2]
    if not args or args[0] not in ("assets", "mirror"):
        print(__doc__)
        return 2
    mode = args[0]
    variant = args[1] if len(args) > 1 else "Checked"
    paths = Paths(variant, exe, root)
    if variant == "CheckedNoObs":
        noobs(paths, "--bs-check" if mode == "assets" else "--bs-mirror")
    elif mode == "assets":
        write_scripts(paths)
        runs = {"ref": ("birth", []), "assets": ("birth", ["--bs-check", "1"])}
        with concurrent.futures.ThreadPoolExecutor(max_workers=len(runs)) as ex:
            res = {n: (rc, so) for n, rc, so in ex.map(lambda n: execute(paths, n, runs[n][0], runs[n][1]), list(runs))}
        check(all(rc == 0 for rc, _ in res.values()), "the runs %s reached their end (exit %s)" % (
            ", ".join(runs), ", ".join("%s %d" % (n, res[n][0]) for n in runs)))
        check_assets(paths, "assets")
        check_p0(paths, ("ref", res["ref"][1]), "assets", res["assets"][1])
    else:
        write_scripts(paths)
        runs = {"ref": ("birth", []), "mirror": ("birth", ["--bs-mirror", "1"]),
                "earth_ref": ("earth", []), "earth": ("earth", ["--bs-mirror", "1"])}
        with concurrent.futures.ThreadPoolExecutor(max_workers=len(runs)) as ex:
            res = {n: (rc, so) for n, rc, so in ex.map(lambda n: execute(paths, n, runs[n][0], runs[n][1]), list(runs))}
        check(all(rc == 0 for rc, _ in res.values()), "the runs %s reached their end (exit %s)" % (
            ", ".join(runs), ", ".join("%s %d" % (n, res[n][0]) for n in runs)))
        check_mirror(paths, "mirror", True)
        check_mirror(paths, "earth", False)
        check_p0(paths, ("ref", res["ref"][1]), "mirror", res["mirror"][1])
        check_p0(paths, ("earth_ref", res["earth_ref"][1]), "earth", res["earth"][1])
    print("EXT_BS_OK" if failed == 0 else "EXT_BS_FAILED=%d" % failed)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
