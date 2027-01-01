# Win7Port: Civ64-Win7.exe, civ64 for Windows 7 SP1 x64

A separate build of civ64, `Civ64-Win7.exe`, that runs on Windows 7 SP1 x64 as well as on newer
Windows. The regular civ64.exe (`claude/port`) is unchanged and keeps requiring Windows 10 1607 or
later. `Civ64-Win7.exe` carries the port's current version (its resources come from the port's
`civ64.rc`); only its file names in the version information differ.

Win7Port holds **no copy of the game or of the port's sources**. Its build compiles `claude/port`'s
own files and changes only how they are compiled and linked, so every port fix reaches the Win7
build at its next build.

## Files

| File | Purpose |
|---|---|
| `build.cmd` | The build. Output: `build\x64\Release\Civ64-Win7.exe` (Git-ignored) |
| `tools\make_rc.py` | Writes `build\civ64-win7.rc` from the port's `win64\civ64.rc`: the same icon, menu background and version; FileDescription "... (civ64) for Windows 7", InternalName `civ64-win7`, OriginalFilename `Civ64-Win7.exe` |
| `win7_compat.h` | Force-included (`/FI`) into `port\platform\win32\host_win32.c` and `port\tests\win32\test_host_win32.c`. Redirects the five calls Windows 7 lacks to wrappers with fallbacks |
| `win64\civ64-win7.manifest` | The port's manifest (same DPI settings), plus a `compatibility` section that declares Windows 7 to 11 |
| `tools\check_imports.py`, `tools\win7-imports.txt` | After each link: every function the exe imports must be on the Windows 7 allowlist |

## What differs from the regular build

| Point | Regular civ64.exe | Win7 build |
|---|---|---|
| `GetDpiForWindow` (user32, Win10 1607) | direct import | looked up at run time; fallback: system DPI (`GetDeviceCaps(LOGPIXELSX)`) |
| `AdjustWindowRectExForDpi` (Win10 1607) | direct import | same; fallback `AdjustWindowRectEx` |
| `GetSystemMetricsForDpi` (Win10 1607) | direct import | same; fallback `GetSystemMetrics` |
| `SystemParametersInfoForDpi` (Win10 1607) | direct import | same; fallback `SystemParametersInfoW` |
| `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION` (Win10 1803) | no timer when it fails; frame waits round up to the 15.6 ms tick | fallback: `timeBeginPeriod(1)` (released at exit) and an ordinary waitable timer |
| Manifest | DPI settings only | adds `supportedOS` Windows 7, 8, 8.1, 10/11 |
| Compiler | MSVC 14.5x (VS 2026, does not support Windows 7 targets) | MSVC 14.44 (the VS 2022 toolset, installed in VS 2026; supports Windows 7) |

On Windows 10 1607 and later, the wrappers find the real functions and the Win7 build behaves like
the regular one. Windows 7 runs the exe system-DPI aware (the manifest's `dpiAware true/pm`), which
is why the system DPI is the right fallback there.

Already Windows 7 safe, no change needed: the dark mode (it only switches on for Windows 10 builds
17763/18362 and later), the file chooser (`IFileOpenDialog`), `SHGetKnownFolderPath`, `waveOut` and
`PlaySoundW`, GDI drawing and the Segoe UI font. The C runtime is linked statically (`/MT`), so
Windows 7 needs no Universal C Runtime update.

## Building

```bat
cmd /c <civ64>\source\Win7Port\build.cmd
```

* Needs the **MSVC 14.44 toolset** (VS 2022's), by default the one installed in Visual Studio 2026:
  `C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Auxiliary\Build\vcvars64.bat -vcvars_ver=14.44`.
  Set `CIV_W7_VCVARS64` to use another vcvars64.bat, e.g. the VS 2022 Build Tools'; it is called without a version.
  The build refuses any MSVC that is not 14.4x.
* Needs `python.exe` on PATH.
* It does not run the port's generation steps. After the port's sources change, run
  `port\build.cmd` first so its generated files (dispatch table, stubs, DOS registry) are current.
* It compiles only the Release variant, `/std:c17` (the port's own build keeps the C11/C99 language
  checks and the Checked/Asan variants).
* The test programs get `/wd4127`: MSVC 14.4x warns on their checks of constants, 14.5x does not.
  `Civ64-Win7.exe` keeps the port's compiler flags.
* Success ends with `WIN7_IMPORTS_OK <n> imports` and `BUILD_OK variant=Win7-Release`.

When the import check reports a new function, check its minimum Windows version. If it exists on
Windows 7, add it to `tools\win7-imports.txt`; if not, add a wrapper to `win7_compat.h`.

## Test switch

`CIV_W7_FALLBACK=1` in the environment makes the wrappers act as on Windows 7 (no DPI functions, no
high-resolution timer). It lets the fallbacks run on a newer Windows.

## Running the Win32 tests

`test_host_win32` reads the version information, icon and menu image of a file named `civ64.exe`
beside it. Run the tests from a folder that holds them and a copy of `Civ64-Win7.exe` named
`civ64.exe`, with the arguments `<port>\build\gamedata <scratch folder>`. Two of its checks then fail
by design: FileDescription and OriginalFilename, which are the Win7 build's own.

## Status

Version 1.2.5, built 2026-10-25 with MSVC 14.44.35207 (version 1.2.4 built 2026-10-24 the same way) (Windows SDK 10.0.26100): 258 imports, all on
the allowlist, none of the four Windows 10 DPI functions; PE header OS version 6.00. On Windows 11,
the five Win32-headless test programs (`w32_test_*.exe`) pass both normally and with
`CIV_W7_FALLBACK=1`, except the two by-design checks above (733 of 735 checks). On this machine,
though, the system DPI equals the monitor DPI, so the fallback run does not tell the two apart.

**Published** 2026-10-25 as an asset of release
[v1.2.5](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.2.5) (Latest): `Civ64-Win7.exe` 1.2.5,
4,937,728 bytes, SHA-256 `f91e3e16cdf5fe3830bcedfcf0040bdc772300ef267c8e95d4653a89b38cdfaa`
(`claude/port/build/pub-stage/RELEASE-NOTES-v1.2.5.md`). Earlier, 2026-10-24, as an asset of release
[v1.2.4](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.2.4): `Civ64-Win7.exe`,
4,933,632 bytes, SHA-256 `d61c39152ef7123135b753d36c612b71baff17eda04850f33970728e6aa7eb2b`; the
release notes (`claude/port/build/pub-stage/RELEASE-NOTES-v1.2.4.md`) list it and say it has not
yet run on Windows 7.

**Not yet run on Windows 7.** That needs a Windows 7 SP1 x64 machine or VM.

## Windows 7 checklist

1. Civ64-Win7.exe starts (no "entry point not found" message) and finds the game files.
2. Window size and title bar at 100% and at 125% DPI; resizing; the remembered window placement.
3. Full screen (Alt+Enter) and back.
4. The window menu (Display, Map zoom, Graphics, About..., Close) and the message boxes: size,
   caption and buttons.
5. "Locate DOS files..." (the file chooser).
6. Sound and music; pause and resume them by opening the window menu.
7. Smooth intro panorama and animations (the timer fallback).

Known limit: on Windows 8.1 and Windows 10 before 1607 the exe runs per-monitor DPI aware, but the
fallback has only the system DPI, so a second monitor with another DPI can get the wrong size.
Windows 7 is not affected, since it has only system DPI awareness.
