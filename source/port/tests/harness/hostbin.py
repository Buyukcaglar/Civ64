"""hostbin.py - where a build variant's programs are (unit MAC0, docs/verify/BRIEF-mac.md).

    hostbin.program(BUILD, "Checked", "civ_harness")

On Windows: BUILD/x64/<variant>/<name>.exe, the path the scripts used before (build.cmd's outputs).
On macOS: BUILD/macos/<arch>/<variant>/<name> (build-mac.sh's outputs), with <arch> from the environment
variable CIV_ARCH (test-mac.sh sets it: arm64, or x86_64 for the Intel half under Rosetta 2), else the
machine's architecture.
"""
import os
import pathlib
import platform
import sys


def program(build, variant, name):
    for d in ("harness/game", "run", "frames", "test"):     # a fresh clone's build folder has none of them
        (pathlib.Path(build) / d).mkdir(parents=True, exist_ok=True)
    if sys.platform == "darwin":
        arch = os.environ.get("CIV_ARCH") or platform.machine()
        return pathlib.Path(build) / "macos" / arch / variant / name
    return pathlib.Path(build) / "x64" / variant / (name + ".exe")
