# Building civ64 from source

This repository holds the complete source of civ64 **except the code of the original game**. The game's own
code is made on your computer, from your own copy of `civ.exe`, by a script that is part of the build. So you
need:

1. this repository,
2. your own `civ.exe` of *Sid Meier's Civilization for Windows* (the supported release, below),
3. a C compiler and Python.

For the DOS, PC-98, Amiga and Atari ST styles you also give the build your own copies of those editions
([below](#the-other-editions)). They are optional.

Only want to play? Download the finished program from the
[latest release](https://github.com/Buyukcaglar/Civ64/releases/latest); you do not need this page.

* [Why the build needs your civ.exe](#why-the-build-needs-your-civexe)
* [The other editions](#the-other-editions)
* [Windows 10 and 11](#windows-10-and-11)
* [Windows 7](#windows-7)
* [macOS](#macos)
* [Running your build](#running-your-build)
* [The tests](#the-tests)
* [What is in the source tree](#what-is-in-the-source-tree)
* [How the recompiler works](#how-the-recompiler-works)
* [When something fails](#when-something-fails)

## Why the build needs your civ.exe

The source has two layers:

| Layer | Where it comes from |
|---|---|
| **civ64's own code:** the Windows 3.1 emulation layer, the Windows and macOS hosts, the graphics styles, map zoom, sounds, the tests, the build scripts, the recompiler | published here, in [source/](source/) |
| **The game itself:** its 699 functions and the C run-time library they use | **not published.** [source/port/recomp](source/port/recomp) makes it from the machine code in your `civ.exe` and writes it to `source/port/core/recomp_*.c` |
| **The parts of the presentation that follow an original program:** the map, the movie, and the screens of the DOS and PC-98 styles, the Amiga and Atari ST music players (33 files) | **not published.** The same folder makes them from your own copies and writes them to `source/port/present` |

The recompiler accepts exactly one release:

| | |
|---|---|
| File | `civ.exe` of *Sid Meier's Civilization for Windows* (MicroProse, for Windows 3.1) |
| Size | 832,512 bytes |
| SHA-256 | `a66ec64020f10adb81613964f3d08a11ea278b6a5a060c8e49d1ea1fd3ba1788` |

To check yours, in PowerShell: `Get-FileHash civ.exe`; on a Mac: `shasum -a 256 civ.exe`.

**Please do not publish the generated files** (`recomp_*.c` and the files listed in `.gitignore`, in your fork or anywhere
else), nor a program's
source that contains them: they are derived from the copyrighted game. The repository's `.gitignore` keeps
them out of your commits.

## The other editions

Each one is optional and only read. Give a folder or a ZIP with the game's files, either in the folder below or by its
environment variable:

| Edition | Folder in `source/port/build` | Variable | File the build checks (SHA-256) |
|---|---|---|---|
| DOS 475.05 | `dosdata` | `CIV_DOS` | `CIV.EXE` `22de2748e3089793644c7e501e2a95b553010ddec34a7ff42f4395cf779c9c2a`, and `MGRAPHIC.EXE`, `EGRAPHIC.EXE` |
| PC-98 | `pc98src` | `CIV_PC98` | `CIV.EXE` `77542180e6c96c9aeece53c64360089395a250d6f4ab82c0efd3a5eaaf22dff7`, or the FDI disk images that hold it |
| Atari ST | `ataridata` | `CIV_ATARI` | `GAME.PRG` |
| Amiga | `amigadata` | `CIV_AMIGA` | `game` |

What you get:

| Built with | Styles and sounds in your program |
|---|---|
| only `civ.exe` | Windows, Modern and SNES |
| + DOS | also DOS VGA and EGA with the DOS sounds, and the Amiga and Atari ST graphics (they use some of the DOS layouts) |
| + DOS and PC-98 | also PC-98 |
| + Amiga, + Atari ST | also the music of that edition |

The build prints what it made and what it left out. A style that was left out shows "Not in this build" in the Options
window; on macOS, choosing it shows a message. Playing in a style still needs that edition's files at run time, as with
the released program.

## Windows 10 and 11

**1. Install the tools**

* **Visual Studio 2022 or later** (the free Community edition or the Build Tools will do) with the workload
  **Desktop development with C++**. The build finds it by itself.
* **Python 3.10 or later** from [python.org](https://www.python.org/downloads/), with "Add python.exe to
  PATH" checked.
* The Python package **capstone**, the disassembler the recompiler uses (tested with 5.0.7 and 6.0.0a11):

  ```
  python -m pip install capstone
  ```

**2. Get the source.** Use Git, or **Code > Download ZIP** on the GitHub page:

```
git clone https://github.com/Buyukcaglar/Civ64.git
cd Civ64
```

**3. Give it your civ.exe.** Either copy it to `source\port\build\gamedata\civ.exe`:

```
mkdir source\port\build\gamedata
copy "D:\CIVWIN\civ.exe" source\port\build\gamedata\
```

or name it, wherever it is, for this command window (it is only read):

```
set CIV_EXE=D:\CIVWIN\civ.exe
```

**4. Build**, in a Command Prompt:

```
source\port\build.cmd game
```

It makes the game core from your `civ.exe`, and the files of the other editions you gave (about a minute), compiles everything and ends with
`BUILD_OK`. The program is

```
source\port\build\x64\Release\civ64.exe
```

The first build compiles about 500 files and takes several minutes; later builds compile only what changed.
By default it uses a quarter of the processor's threads and a low priority, so that you can go on working. For
a faster build:

```
set CIV_BUILD_JOBS=8
set CIV_PRIORITY=normal
```

From PowerShell, use `$env:CIV_EXE = 'D:\CIVWIN\civ.exe'` in place of `set`, and
`cmd /c source\port\build.cmd game`.

**Other builds**

| Command | Makes |
|---|---|
| `build.cmd game` | `civ64.exe` |
| `build.cmd fast` | `civ64.exe` and the test programs |
| `build.cmd fast checked` | the same with the run-time checks, and `civ_harness.exe`, which plays the game without a window |
| `build.cmd` | the full build: every portable file compiled as C11 and C17 and parsed as C99. It also needs the Visual Studio component **C++ Clang tools for Windows** (clang-tidy) and takes much longer |

## Windows 7

`Civ64-Win7.exe` is the same program built so that it also starts on Windows 7 SP1 (64-bit). It needs the
**MSVC 14.4x toolset** (Visual Studio 2022's; in a later Visual Studio, the individual component "MSVC v143").

First build `source\port\build.cmd game` (above): it makes the game core. Then name the toolset's
`vcvars64.bat` and build:

```
set CIV_W7_VCVARS64=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat
source\Win7Port\build.cmd
```

The result is `source\Win7Port\build\x64\Release\Civ64-Win7.exe`. Details:
[source/Win7Port/README.md](source/Win7Port/README.md).

## macOS

For macOS 13 or later, on Apple silicon or Intel:

```
xcode-select --install
python3 -m venv ~/civ64-venv && source ~/civ64-venv/bin/activate
python3 -m pip install capstone
git clone https://github.com/Buyukcaglar/Civ64.git && cd Civ64
export CIV_EXE="$HOME/CIVWIN/civ.exe"
source/port/build-mac.sh release
```

The application is `source/port/build/macos/<arm64 or x86_64>/Release/Civ64.app`. `--arch x86_64` or
`--arch arm64` chooses the processor. `package-mac.sh` makes the universal, signed and notarized disk image; it
needs an Apple developer account (`CIV64_SIGN_IDENTITY`, `CIV64_NOTARY_PROFILE`), and nobody needs it to play
their own build.

> The macOS build **with the recompiled core** has not been run on a Mac yet. The generated code passes
> clang's checks with the options of `build-mac.sh`. If it fails for you, please
> [open an issue](https://github.com/Buyukcaglar/Civ64/issues) with the last lines of the output.

## Running your build

Your program works like the released one: put `civ64.exe` in a folder of its own and start it. The first time,
it asks for your game's `civ.exe` and copies the game's files it needs into a `GameData` folder beside itself.
Building needs only `civ.exe`; **playing needs all the game's files** (the `.rsc` and `.wav` files,
`civfonts.fon` and the others). The [User Guide](docs/USER-GUIDE.md) says the rest.

## The tests

The tests need more than the build does:

* all files of the Windows game in `source\port\build\gamedata`;
* for the DOS graphics' tests, the files of *Civilization for DOS* 475.05 in `source\port\build\dosdata`;
* a build with every edition ([above](#the-other-editions)): without one, the tests of its screens fail.

Build with `build.cmd fast checked`, then run one test program, or play scripted games without a window:

```
cd source\port
build\x64\Checked\test_rt.exe build\gamedata build\test
python -B tests\harness\scenarios.py Checked
```

More of them, run in the same way:

| Command, in `source\port` | Checks | Built from this source with every edition (2027-01-01) |
|---|---|---|
| `test.cmd --section unit Checked` | every unit test program | all pass but one check: `test_pdos_cityview` expects the spacing that the released 1.3.6 gives the citizens of PC-98 cities of size 11 to 21; the code made from the PC-98 program spaces them as that program does |
| `test.cmd --section harness_stub Checked` | the emulation layer without the game | passes |
| `test.cmd --section d3a_obs_lint Checked` | rules for the presentation code | passes |
| `python -B tests\harness\scenarios.py Checked` | every feature of the game, scripted | passes, 108 of 108 rows |
| `python -B tests\harness\p4tests.py Checked` | fonts, clocks, `civ.prf`, saved data | passes, 150 checks |
| `python -B tests\harness\uninit.py Checked` | whole games played to their end | passes |

`test.cmd` without arguments runs every section of the project's own suite. Some of them compare with material that is
not published (the listings, memory snapshots of the unpublished core), so it does not pass as a whole here.

## What is in the source tree

| Folder | Holds |
|---|---|
| `source/port/recomp` | the recompiler: makes the game core from `civ.exe` |
| `source/port/core` | the core's interface: the names, addresses, parameters and stack frames of the game's functions, the layout of its data. The recompiler adds the code |
| `source/port/platform/w16` | the 16-bit machine (memory, stack, registers) and the Windows 3.1 functions the game calls |
| `source/port/platform/win32`, `platform/macos` | the Windows and macOS hosts |
| `source/port/win64`, `macos` | the programs themselves: start, settings, finding the game's files |
| `source/port/rt` | the interface of the C run-time library, and its floating-point formats |
| `source/port/res` | readers of the game's resource, sound and picture files |
| `source/port/present` | what you see: scaling, map zoom, windowless play, the DOS, Amiga, Atari ST, PC-98 and SNES styles, graphics mods |
| `source/port/gen` | scripts that made tables of the source, and the graphics-mod tools |
| `source/port/tests` | the tests |
| `source/port/third_party` | libmt32emu (Munt), unchanged; the Chicago font's licence |
| `source/Win7Port` | the Windows 7 build |
| `scripts` | finds Visual Studio |

Comments in the source often name records such as `ext-WL-record.md` or `DESIGN.md`: they are in
[docs/](docs/README.md). Some mention `claude/src` or `core/seg...c`: those are the recovered C and the core
translated from it, which the released programs are built from and which are not published.

## How the recompiler works

[`recomp.py`](source/port/recomp/recomp.py) reads `civ.exe` as Windows 3.1's loader would, follows the
machine code of every function the game can reach, and writes one C function for each, which does what each
instruction does on civ64's 16-bit memory, stack and registers. It then connects them through the published
interface headers. Nothing in it is a copy of the game's code, and it checks your file's SHA-256 first.

civ64 changes the original's behaviour in three small places (a crash with the spaceship screen, roads on
Ocean squares, city names at the map's top edge). They are written by hand in
[`patches.py`](source/port/recomp/patches.py).

**It is the same game as the released program.** The released programs are built from the C that was recovered
function by function; the recompiled core is a second, independent route to the same behaviour. Both were
played side by side by the test harness on 2026-12-31:

* two whole games, of 92 and 111 turns: the same events, the same number of frames, and not one differing byte in the
  game's data at the end;
* loading, saving, world generation and new games: the saved files are equal;
* the scripted feature runs: the same events; in 12 of 64 runs a few test counters differ, because the recompiled code
  counts every pass of a loop and the recovered C counts some of them once.

What differs is scratch data on the emulated stack and the emulated registers.

**The presentation files** come from [`editions.py`](source/port/recomp/editions.py). For each one, `recomp/editions/` has a
description of which routines to take from which program, and the code of civ64 around them (`*.glue.c`). Each file was
compared with the one in the released program, over tens of thousands of random states. They differ where the released
program has small errors, for example a wrong colour of a lone road on the PC-98 map, and they are somewhat slower:
scrolling a full map took 26 ms of processor time a step instead of 18.

If you want to change the game's rules, `patches.py` is the place: C statements that run before the
instruction at a given address. For unit statistics you need no build at all: see `units.ini` in the
[User Guide](docs/USER-GUIDE.md).

## When something fails

| Message | What to do |
|---|---|
| `... is not the supported civ.exe` | Another release or edition, or a patched file. Only the release above works; the DOS game's `CIV.EXE` does not. |
| `recomp.py: ... No such file or directory` | Step 3: `CIV_EXE`, or `source\port\build\gamedata\civ.exe`. |
| `the Python package capstone is missing` | `python -m pip install capstone`, with the same `python` that is first on PATH. |
| `'python.exe' is not recognized`, or the Microsoft Store opens | Install Python from python.org with "Add python.exe to PATH", and open a new command window. |
| `CIV_TOOLCHAIN_ERROR=MSVC x64 tools were not found` | Install the workload **Desktop development with C++**, or set `CIV_VCVARS64` to your `vcvars64.bat`. |
| `BUILD_ERROR=clang-tidy not found` | You ran the full build. Use `build.cmd game`, or add the component **C++ Clang tools for Windows**. |
| `'vswhere.exe' is not recognized` | Harmless; the build goes on. |
| A compiler error in a `recomp_*.c` file | Delete `source\port\build\cache\recomp.stamp` and build again. If it stays, open an issue with the message, **without** the generated file. |

Questions and problems: [github.com/Buyukcaglar/Civ64/issues](https://github.com/Buyukcaglar/Civ64/issues).
