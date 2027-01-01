"""fastbuild.py - `build.cmd fast`: an interim build of one variant, incremental, a few compiles at a time.

    C:/Python314/python -B fastbuild.py        (run by build.cmd fast, in its environment)

build.cmd sets the variant (VARIANT, PORT, B, OUT, OBJ, CFLAGS, LFLAGS, INCS, W32LIBS, the source lists PORTSRC
and W32SRC; libmt32emu's MT32SRC, CXXFLAGS, CXXINCS and MT32LIB) and runs the generation steps before.  The steps
are build.cmd's /std:c17 compiles, its libmt32emu compiles and lib step, its rc step and its links: the same
commands (cl adds /FS: several compiles write the variant's PDB at the same time and /sourceDependencies: the
headers a source read), the same objects, library, programs and build\\portable-<variant>.rsp.
Not run: the /std:c11 compiles, the C99 parse and the clang-tidy probe of the full build; `build.cmd all` and
the full Checked suite run them before a release (DESIGN.md section 1).

Incremental: a source is compiled again when its content, the content of a header it read (the toolchain's
own headers through VCToolsVersion, WindowsSDKVersion and UCRTVersion), its command or its object changed; a
program is linked again when its command or the time or size of one of its inputs changed (link's /INCREMENTAL,
the /DEBUG default, then updates it in place).  Stale programs are removed as build.cmd removes them: a test
whose source is gone, civ_harness.exe in Release, and on a failed step every program not up to date.
State, logs and dependency lists: OBJ\\fast (state.json).  The run and its compilers and linkers have
below-normal priority (testpar.lower_priority, CIV_PRIORITY=normal: unchanged); CIV_BUILD_JOBS: processes at
a time (default a quarter of the logical processors, at least 2).
Prints one summary line, BUILD_ERROR lines after the log of a failed step; exit status 0 or 1.
"""
import concurrent.futures
import glob
import hashlib
import json
import os
import re
import subprocess
import sys
import time

from testpar import lower_priority

ENV = os.environ
TOOL = "|".join(ENV.get(k, "") for k in ("VCToolsVersion", "WindowsSDKVersion", "UCRTVersion"))


def norm(p):
    return os.path.normcase(os.path.abspath(p))


def sig(path):
    """an output's or link input's time and size (None: missing)"""
    try:
        st = os.stat(path)
    except OSError:
        return None
    return [st.st_mtime_ns, st.st_size]


class Digests:
    """the content digests of sources and headers, read again only when a file's time or size changed"""

    def __init__(self, cache):
        self.cache = cache
        self.used = {}

    def __call__(self, path):
        k = norm(path)
        if k not in self.used:
            s = sig(k)
            c = self.cache.get(k)
            if s is None:
                c = None
            elif not (c and c[:2] == s):
                with open(k, "rb") as f:
                    c = s + [hashlib.blake2b(f.read(), digest_size=16).hexdigest()]
            self.used[k] = c
        c = self.used[k]
        return None if c is None else c[2]


class Unit:
    """a compile: build.cmd's command for SRC into OBJDIR (its group's PDB there); CXX: libmt32emu's C++ command"""

    def __init__(self, src, objdir, group, fast, cxx=False):
        self.src = src
        self.name = os.path.splitext(os.path.basename(src))[0]
        self.group = group
        self.cxx = cxx
        self.obj = os.path.join(objdir, self.name + ".obj")
        self.deps = os.path.join(fast, group, self.name + ".json")
        self.log = os.path.join(fast, group, self.name + ".log")
        if cxx:
            self.cmd = 'cl %s /FS %s /Fo"%s" /Fd"%s" /sourceDependencies "%s" "%s"' % (
                ENV["CXXFLAGS"], ENV["CXXINCS"], self.obj, os.path.join(objdir, "vc.pdb"), self.deps, src)
        else:
            self.cmd = 'cl %s /FS /std:c17 %s /Fo"%s" /Fd"%s" /sourceDependencies "%s" "%s"' % (
                ENV["CFLAGS"], ENV["INCS"], self.obj, os.path.join(objdir, "vc.pdb"), self.deps, src)


class Prog:
    """a link: build.cmd's command for EXE; INPUTS are the files it reads"""

    def __init__(self, exe, flags, objs, tail, fast, extra_inputs=()):
        self.exe = exe
        self.name = os.path.splitext(os.path.basename(exe))[0]
        self.log = os.path.join(fast, "link", self.name + ".log")
        self.inputs = list(objs) + list(extra_inputs)
        self.cmd = 'link %s %s /OUT:"%s" %s %s' % (ENV["LFLAGS"], flags, exe, " ".join('"%s"' % o for o in objs), tail)


def quoted(name):
    return re.findall(r'"([^"]*)"', ENV.get(name, ""))


def run_logged(cmd, log):
    """the command's output to its log (a file, not a pipe: mspdbsrv may keep cl's handles open)"""
    t = time.monotonic()
    with open(log, "wb") as f:
        rc = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL).returncode
    return rc, time.monotonic() - t


def show(log):
    try:
        with open(log, "rb") as f:
            sys.stdout.buffer.write(f.read())
    except OSError:
        pass
    sys.stdout.flush()


def remove(path):
    try:
        os.remove(path)
    except FileNotFoundError:
        pass


def main():
    lower_priority()
    t0 = time.monotonic()
    variant, port, b, out, obj = (ENV[k] for k in ("VARIANT", "PORT", "B", "OUT", "OBJ"))
    fast = os.path.join(obj, "fast")
    for d in ("c17", "mt32emu", "host", "win32", "link"):
        os.makedirs(os.path.join(fast, d), exist_ok=True)
    for d in ("c17", "mt32emu", "host", "win32"):
        os.makedirs(os.path.join(obj, d), exist_ok=True)
    os.makedirs(out, exist_ok=True)
    state_path = os.path.join(fast, "state.json")
    try:
        with open(state_path, "r", encoding="utf-8") as f:
            state = json.load(f)
    except (OSError, ValueError):
        state = {}
    objects, programs = state.get("objects", {}), state.get("programs", {})
    digest = Digests(state.get("files", {}))
    system = tuple(norm(d) + os.sep for d in ENV.get("INCLUDE", "").split(";") if d)
    jobs = int(ENV.get("CIV_BUILD_JOBS") or max(2, (os.cpu_count() or 4) // 4))

    # ---- the compiles (build.cmd's order of groups; the portable list is its loop's)
    portable = [Unit(s, os.path.join(obj, "c17"), "c17", fast)
                for g in quoted("PORTSRC") for s in sorted(glob.glob(g), key=str.lower)]
    mt32 = [Unit(s, os.path.join(obj, "mt32emu"), "mt32emu", fast, cxx=True) for s in quoted("MT32SRC")]
    mt32lib = ENV["MT32LIB"]
    host_dir = os.path.join(obj, "host")
    tests = sorted(glob.glob(os.path.join(port, "tests", "test_*.c")), key=str.lower)
    game_only = bool(ENV.get("CIV_GAME_ONLY"))        # build.cmd game: civ64.exe without the test programs
    if game_only:
        tests = []
    host = [Unit(os.path.join(port, "tests", "headless", "host_headless.c"), host_dir, "host", fast)]
    host += [Unit(t, host_dir, "host", fast) for t in tests]
    harness = []
    if variant != "Release" and not game_only:
        harness = [Unit(os.path.join(port, "tests", "headless", h + ".c"), host_dir, "host", fast)
                   for h in ("harness", "harness_main", "stub_core")]
    w32_dir = os.path.join(obj, "win32")
    w32 = [Unit(s, w32_dir, "win32", fast) for s in quoted("W32SRC")]
    w32_tests = sorted(glob.glob(os.path.join(port, "tests", "win32", "test_*.c")), key=str.lower)
    if game_only:
        w32_tests = []
    w32t = [Unit(t, w32_dir, "win32", fast) for t in w32_tests]
    units = portable + mt32 + host + harness + w32 + w32t

    def current(u):
        r = objects.get(norm(u.obj))
        return (r is not None and r["cmd"] == u.cmd and r["tool"] == TOOL and r["src"] == digest(u.src)
                and r["obj"] == sig(u.obj) and all(digest(h) == d for h, d in r["deps"].items()))

    stale = [u for u in units if not current(u)]
    for u in stale:
        objects.pop(norm(u.obj), None)
        digest(u.src)       # the content compiled: read before the compile
    stale.sort(key=lambda u: -os.path.getsize(u.src))
    failed = []
    stop = [False]
    ncompiled = 0

    def compile_one(u):
        if stop[0]:     # after a failed compile: no new ones
            return u, None, 0.0
        remove(u.obj)       # a failed compile leaves no older object behind
        remove(u.deps)
        rc, secs = run_logged(u.cmd, u.log)
        if rc != 0:
            stop[0] = True
        return u, rc, secs

    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        for u, rc, secs in pool.map(compile_one, stale):
            if rc is None:
                continue
            if rc != 0:
                failed.append(u)
                continue
            try:
                with open(u.deps, "r", encoding="utf-8") as f:
                    inc = json.load(f)["Data"]["Includes"]
            except (OSError, ValueError, KeyError):
                inc = None
            if inc is None:
                print("BUILD_ERROR=no dependency list %s from the compile of %s" % (u.deps, u.src))
                failed.append(None)
                continue
            objects[norm(u.obj)] = {"cmd": u.cmd, "tool": TOOL, "src": digest(u.src), "obj": sig(u.obj),
                                    "deps": {norm(h): digest(h) for h in inc if not norm(h).startswith(system)}}
            ncompiled += 1
    for u in failed:
        if u is not None:
            show(u.log)
            if u.cxx:
                print("BUILD_ERROR=libmt32emu source %s failed to compile" % u.src)
            else:
                print("BUILD_ERROR=/std:c17 failed for %s" % u.src)

    # ---- libmt32emu's objects into mt32emu.lib (build.cmd's lib step), again when one of them changed
    lib_cmd = 'lib /nologo /OUT:"%s" %s' % (mt32lib, " ".join('"%s"' % u.obj for u in mt32))
    lib_in = hashlib.blake2b(json.dumps([lib_cmd, TOOL, [sig(u.obj) for u in mt32]]).encode(),
                             digest_size=16).hexdigest()
    if not failed:
        r = state.get("lib")
        if not (r and r["in"] == lib_in and r["lib"] == sig(mt32lib)):
            state.pop("lib", None)
            remove(mt32lib)
            rc, _ = run_logged(lib_cmd, os.path.join(fast, "link", "mt32emu-lib.log"))
            if rc != 0 or not os.path.exists(mt32lib):
                show(os.path.join(fast, "link", "mt32emu-lib.log"))
                print("BUILD_ERROR=lib failed for mt32emu.lib")
                failed.append(None)
            else:
                state["lib"] = {"in": lib_in, "lib": sig(mt32lib)}

    # ---- the programs (build.cmd's links; the portable objects and mt32emu.lib through its response file)
    rsp = os.path.join(b, "portable-%s.rsp" % variant)
    with open(rsp, "w", newline="\r\n") as f:
        for u in portable:
            f.write('"%s"\n' % u.obj)
        f.write('"%s"\n' % mt32lib)
    pobj = [u.obj for u in portable] + [mt32lib]
    at_rsp = '@"%s"' % rsp
    w32libs = ENV.get("W32LIBS", "")
    headless = host[0].obj
    progs = [Prog(os.path.join(out, u.name + ".exe"), "/SUBSYSTEM:CONSOLE", [u.obj, headless], at_rsp, fast, pobj)
             for u in host[1:]]
    if harness:
        h = {u.name: u.obj for u in harness}
        progs.append(Prog(os.path.join(out, "civ_harness.exe"), "/STACK:16777216 /SUBSYSTEM:CONSOLE",
                          [h["harness_main"], h["harness"], h["stub_core"], headless], at_rsp, fast, pobj))
    else:
        remove(os.path.join(out, "civ_harness.exe"))
    res = os.path.join(w32_dir, "civ64.res")
    rc_file = os.path.join(port, "win64", "civ64.rc")
    manifest = os.path.join(port, "win64", "civ64.manifest")
    w = {u.name: u.obj for u in w32}
    progs.append(Prog(os.path.join(out, "civ64.exe"), "/STACK:16777216 /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup "
                      '/MANIFEST:EMBED /MANIFESTINPUT:"%s"' % manifest, [u.obj for u in w32] + [res],
                      "%s %s" % (at_rsp, w32libs), fast, pobj + [manifest]))
    lib_objs = [w[n] for n in ("civ64_start", "civ64_cfg", "civ64_locate", "host_win32")]
    progs += [Prog(os.path.join(out, "w32_%s.exe" % u.name), "/STACK:16777216 /SUBSYSTEM:CONSOLE", [u.obj] + lib_objs,
                   "%s %s" % (at_rsp, w32libs), fast, pobj) for u in w32t]
    wanted = {norm(p.exe) for p in progs}
    for pat in ("test_*.exe", "w32_*.exe"):     # a test whose source is gone
        for e in glob.glob(os.path.join(out, pat)):
            if norm(e) not in wanted:
                remove(e)

    def inputs_sig(p):
        return hashlib.blake2b(json.dumps([p.cmd, TOOL, [sig(i) for i in p.inputs]]).encode(),
                               digest_size=16).hexdigest()

    def linked(p):
        r = programs.get(norm(p.exe))
        return r is not None and r["in"] == inputs_sig(p) and r["exe"] == sig(p.exe)

    nlinked = 0
    if not failed:
        # the icon and version resource (win64\civ64.rc and the files beside it that it names)
        rc_cmd = 'rc /nologo /fo "%s" "%s"' % (res, rc_file)
        rc_in = {norm(f): digest(f) for f in glob.glob(os.path.join(port, "win64", "*"))
                 if os.path.isfile(f) and os.path.splitext(f)[1].lower() not in (".c", ".h")}
        r = state.get("rc")
        if not (r and r["cmd"] == rc_cmd and r["tool"] == TOOL and r["in"] == rc_in and r["res"] == sig(res)):
            state.pop("rc", None)
            rc, _ = run_logged(rc_cmd, os.path.join(fast, "link", "civ64-rc.log"))
            if rc != 0:
                show(os.path.join(fast, "link", "civ64-rc.log"))
                print("BUILD_ERROR=rc failed for civ64.rc")
                failed.append(None)
            else:
                state["rc"] = {"cmd": rc_cmd, "tool": TOOL, "in": rc_in, "res": sig(res)}
    if not failed:
        todo = [p for p in progs if not linked(p)]
        for p in todo:
            programs.pop(norm(p.exe), None)
        with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
            for p, (rc, secs) in zip(todo, pool.map(lambda p: run_logged(p.cmd, p.log), todo)):
                if rc != 0 or not os.path.exists(p.exe):
                    show(p.log)
                    print("BUILD_ERROR=link failed for %s" % p.name)
                    remove(p.exe)
                    failed.append(None)
                    continue
                programs[norm(p.exe)] = {"in": inputs_sig(p), "exe": sig(p.exe)}
                nlinked += 1
    if failed:
        for p in progs:     # build.cmd removes the programs before it builds them: none older is left behind
            if not linked(p):
                remove(p.exe)

    kept = {norm(u.obj) for u in units}
    state = {"objects": {k: v for k, v in objects.items() if k in kept},
             "programs": {k: v for k, v in programs.items() if k in wanted},
             "files": digest.used, "rc": state.get("rc"), "lib": state.get("lib")}
    tmp = state_path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(state, f)
    os.replace(tmp, state_path)
    print("fast build %s: compiled %d of %d sources, linked %d of %d programs, %d at a time; %.1f s" % (
        variant, ncompiled, len(units), nlinked, len(progs), jobs,
        time.monotonic() - t0))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
