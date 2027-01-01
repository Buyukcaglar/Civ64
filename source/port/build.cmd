@echo off
rem build.cmd - civ64 port build (x64-port-prompt.md 5.0).  Run by full path:
rem     cmd /c <civ64>\source\port\build.cmd [fast] [checked [noobs]|asan]
rem     cmd /c <civ64>\source\port\build.cmd all
rem     cmd /c <civ64>\source\port\build.cmd game
rem `game` (the published source, BUILDING.md): civ64.exe alone, as `fast` builds it, without the test programs.
rem The published source has no core\seg*.c (the core recovered from the original program): there recomp\recomp.py
rem makes the core and the run-time library from the builder's own civ.exe, build\gamedata\civ.exe or the file
rem that the environment variable CIV_EXE names, before the first compile and again when it or recomp changes.
rem (the arguments in any order).  `fast` (interim builds, the user's direction of 2026-10-29): the variant's
rem programs from the /std:c17 objects only, incremental and a few compiles at a time at below-normal
rem priority (tests\harness\fastbuild.py; the generation steps run as below).  Not run: the /std:c11 compiles,
rem the C99 parse and the clang-tidy probe.  Before a release: `build.cmd all` and the full Checked suite
rem (DESIGN.md section 1).  Without `fast`, the full build:
rem Steps: MSVC environment; language checks of the portable layers (core, rt, platform\w16 and
rem present and res, the extension's presentation layer and resource readers):
rem /std:c11 and /std:c17 with /W4 /WX /permissive- /fp:precise, and a C99 parse with the
rem clang front end of Visual Studio; then the test programs and (when present) civ64.exe.
rem Variants: Release; Checked (CIV_CHECKED=1: image bounds, statement markers, the harness);
rem Asan (the Checked definitions plus /fsanitize=address; tests and harness, run only through
rem test.cmd asan, which has the ASan runtime on PATH; prompt 5.0 and acceptance 7);
rem CheckedNoObs (`checked noobs`: Checked with CIV_OBSERVER=0, the observer compiled out).
rem `all` (unit CY, docs\ext-CY-record.md; the phase gates): the generation steps and the clang-tidy
rem probe once, then Checked, CheckedNoObs and Release at the same time through
rem tests\harness\testpar.py build-all, each `build.cmd <variant> --nogen` into its own build\x64 and
rem build\obj directories with its own logs (build\cl-c11-<variant>.log ...; build\build-all-
rem <variant>.log its output), printed in that order, then BUILD_ALL_OK.  The same compiler and
rem linker commands as the three builds one after another; Asan is not part of it.
rem --nogen (internal, for `all`): no generation steps, the per-variant log names.
rem a variant of `build.cmd all` (--nogen) runs in the MSVC environment build.cmd all set up
set "CY_SUB="
for %%a in (%*) do if /i "%%~a"=="--nogen" set "CY_SUB=1"
rem VSCMD_SKIP_SENDTELEMETRY: vcvars64 would otherwise leave a `start /b` PowerShell (its telemetry) that
rem holds the caller's redirected log open after the build
if not defined CY_SUB (
    set "VSCMD_SKIP_SENDTELEMETRY=1"
    call "%~dp0..\..\scripts\Setup-Msvc.cmd" || exit /b 2
)
setlocal EnableDelayedExpansion
set "PORT=%~dp0"
set "PORT=%PORT:~0,-1%"
set "B=%PORT%\build"
rem the arguments (any order): checked, noobs (with checked), asan, fast; all alone; --nogen (internal)
set "A_CHECKED="
set "A_NOOBS="
set "A_ASAN="
set "ALL="
set "FAST="
set "CIV_GAME_ONLY="
set "NOGEN="
set "BADARG="
for %%a in (%*) do (
    set "K="
    if /i "%%~a"=="checked" (set "A_CHECKED=1" & set "K=1")
    if /i "%%~a"=="noobs" (set "A_NOOBS=1" & set "K=1")
    if /i "%%~a"=="asan" (set "A_ASAN=1" & set "K=1")
    if /i "%%~a"=="all" (set "ALL=1" & set "K=1")
    if /i "%%~a"=="fast" (set "FAST=1" & set "K=1")
    if /i "%%~a"=="game" (set "FAST=1" & set "CIV_GAME_ONLY=1" & set "K=1")
    if /i "%%~a"=="--nogen" (set "NOGEN=1" & set "K=1")
    if not defined K set "BADARG=%%~a"
)
if defined BADARG (
    echo BUILD_ERROR=unknown argument "!BADARG!": build.cmd [game, fast] [checked [noobs], asan] or build.cmd all
    exit /b 2
)
if defined A_CHECKED if defined A_ASAN set "BADARG=checked with asan"
if defined A_NOOBS if not defined A_CHECKED set "BADARG=noobs without checked"
if defined ALL if defined A_CHECKED set "BADARG=all with a variant"
if defined ALL if defined A_ASAN set "BADARG=all with a variant"
if defined ALL if defined FAST set "BADARG=all with fast (all is the full build of three variants)"
if defined BADARG (
    echo BUILD_ERROR=build.cmd: !BADARG!
    exit /b 2
)
set "VARIANT=Release"
set "DEFS=/D_CRT_SECURE_NO_WARNINGS"
set "SAN="
if defined A_CHECKED (
    set "VARIANT=Checked"
    set "DEFS=/D_CRT_SECURE_NO_WARNINGS /DCIV_CHECKED=1"
)
rem `checked noobs`: the Checked definitions without the observer (CIV_OBSERVER=0; extension D3,
rem ext-d1-draft-A.md 9): G-1 runs on it as on Checked
if defined A_NOOBS (
    set "VARIANT=CheckedNoObs"
    set "DEFS=/D_CRT_SECURE_NO_WARNINGS /DCIV_CHECKED=1 /DCIV_OBSERVER=0"
)
if defined A_ASAN (
    set "VARIANT=Asan"
    set "DEFS=/D_CRT_SECURE_NO_WARNINGS /DCIV_CHECKED=1"
    set "SAN=/fsanitize=address"
)
rem unit CY: `all` and --nogen (above); LT names the logs of a variant of `all`
set "LT="
if defined NOGEN set "LT=-%VARIANT%"
set "OUT=%B%\x64\%VARIANT%"
set "OBJ=%B%\obj\%VARIANT%"
rem /wd4702: unreachable code kept by rules 6.7/6.8 (DESIGN.md section 1)
rem /wd4127: MSVC 14.4x (VS 2022) warns on comparisons of constants that 14.5x accepts
set "CFLAGS=/nologo /c /W4 /WX /permissive- /fp:precise /MT /O2 /Zi /wd4702 /wd4127 %SAN% %DEFS%"
rem /WX: a linker warning fails the build too (phase 6: no warnings beyond the /wd list)
set "LFLAGS=/nologo /DEBUG /WX"
if defined SAN set "LFLAGS=/nologo /DEBUG /INCREMENTAL:NO /WX"
rem third_party\mt32emu-config: libmt32emu's config.h, which its header mt32emu.h reads (res\mt32_synth.c)
set "INCS=/I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen" /I"%PORT%\third_party\mt32emu-config""
rem libmt32emu 2.8.3 (OPT-AUDIO-MT32-03, the user's decision of 2026-10-29; third_party\README.md): its C++ sources,
rem unchanged, with its own CMake build's definitions for MSVC and the internal resampler, compiled into
rem mt32emu.lib, which the portable response file names (a link takes only the members its program uses).  /W3:
rem the library's level (it has /W4 conversion warnings of its own); /WX: any warning fails the build.
set "MT32DIR=%PORT%\third_party\mt32emu\src"
set "MT32SRC="%MT32DIR%\Analog.cpp" "%MT32DIR%\BReverbModel.cpp" "%MT32DIR%\Display.cpp" "%MT32DIR%\File.cpp" "%MT32DIR%\FileStream.cpp" "%MT32DIR%\LA32FloatWaveGenerator.cpp" "%MT32DIR%\LA32Ramp.cpp" "%MT32DIR%\LA32WaveGenerator.cpp" "%MT32DIR%\MidiStreamParser.cpp" "%MT32DIR%\Part.cpp" "%MT32DIR%\Partial.cpp" "%MT32DIR%\PartialManager.cpp" "%MT32DIR%\Poly.cpp" "%MT32DIR%\ROMInfo.cpp" "%MT32DIR%\Synth.cpp" "%MT32DIR%\Tables.cpp" "%MT32DIR%\TVA.cpp" "%MT32DIR%\TVF.cpp" "%MT32DIR%\TVP.cpp" "%MT32DIR%\sha1\sha1.cpp" "%MT32DIR%\SampleRateConverter.cpp" "%MT32DIR%\c_interface\c_interface.cpp" "%MT32DIR%\srchelper\srctools\src\FIRResampler.cpp" "%MT32DIR%\srchelper\srctools\src\SincResampler.cpp" "%MT32DIR%\srchelper\srctools\src\IIR2xResampler.cpp" "%MT32DIR%\srchelper\srctools\src\LinearResampler.cpp" "%MT32DIR%\srchelper\srctools\src\ResamplerModel.cpp" "%MT32DIR%\srchelper\InternalResampler.cpp""
set "CXXFLAGS=/nologo /c /W3 /WX /EHsc /permissive- /fp:precise /MT /O2 /Zi /std:c++14 %SAN% /D_CRT_SECURE_NO_WARNINGS /D_CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES=1 /DMT32EMU_WITH_INTERNAL_RESAMPLER /DMT32EMU_WITH_STD_SNPRINTF"
set "CXXINCS=/I"%PORT%\third_party\mt32emu-config""
set "MT32LIB=%OBJ%\mt32emu.lib"
rem the sources of both modes: the portable layers, the Win32 back end
set "PORTSRC="%PORT%\platform\w16\*.c" "%PORT%\present\*.c" "%PORT%\present\dos\*.c" "%PORT%\present\dosx\*.c" "%PORT%\present\map\*.c" "%PORT%\present\bs\*.c" "%PORT%\present\modern\*.c" "%PORT%\res\*.c" "%PORT%\rt\*.c" "%PORT%\core\*.c" "%PORT%\core\gen\*.c""
set "W32SRC="%PORT%\platform\win32\host_win32.c" "%PORT%\win64\civ64_main.c" "%PORT%\win64\civ64_game.c" "%PORT%\win64\civ64_start.c" "%PORT%\win64\civ64_cfg.c" "%PORT%\win64\civ64_locate.c""
rem version.lib: GetFileVersionInfoW in test_host_win32 (extension LP: civ64.exe's VERSIONINFO)
set "W32LIBS=user32.lib gdi32.lib winmm.lib shell32.lib ole32.lib uuid.lib advapi32.lib dwmapi.lib uxtheme.lib version.lib comdlg32.lib"
for %%d in ("%OUT%" "%OBJ%\c11" "%OBJ%\c17" "%OBJ%\host" "%OBJ%\mt32emu") do if not exist "%%~d" mkdir "%%~d"

rem The dispatch table's function pointers and the fault-stub files rt\rt_unimpl.c and
rem platform\w16\w16_unimpl.c follow the functions that core, rt and w16 define: regenerate
rem them first (deterministic; DESIGN.md section 2).  oob_allowlist writes the checked build's
rem out-of-range allowlist build\cache\oob-allowlist.txt from the OOB comments of core.
rem The DOS asset store's pins and table descriptors (extension D2, ext-d1-draft-E.md E.4.1, E.10):
rem present\dos\pdos_registry.h/.c from tests\dos-files.txt and docs\dos\OFFSETS.md.
rem (not in a variant of `build.cmd all`, whose generation steps ran before)
rem the published source (above): the recompiled core instead of the first three; their outputs are in the tree
set "GENS=dispatch interfaces oob_allowlist"
if not exist "%PORT%\core\seg002_1008_s.c" set "GENS="
if not defined NOGEN if not defined GENS (
    if not defined CIV_EXE set "CIV_EXE=%B%\gamedata\civ.exe"
    "python.exe" -B "%PORT%\recomp\recomp.py" --exe "!CIV_EXE!" --cache "%B%\cache"
    if errorlevel 1 (
        echo BUILD_ERROR=recomp\recomp.py failed: BUILDING.md says which civ.exe and Python package it needs
        exit /b 1
    )
    rem the presentation files that follow the games' own programs (recomp\editions): from the same civ.exe and, for
    rem each other edition, the builder's own copy when there is one; without it that edition's part is left out
    if not defined CIV_DOS set "CIV_DOS=%B%\dosdata"
    if not defined CIV_PC98 set "CIV_PC98=%B%\pc98src"
    if not defined CIV_ATARI set "CIV_ATARI=%B%\ataridata"
    if not defined CIV_AMIGA set "CIV_AMIGA=%B%\amigadata"
    "python.exe" -B "%PORT%\recomp\editions.py" --win "!CIV_EXE!" --dos "!CIV_DOS!" --pc98 "!CIV_PC98!" --atari "!CIV_ATARI!" --amiga "!CIV_AMIGA!"
    if errorlevel 1 (
        echo BUILD_ERROR=recomp\editions.py failed
        exit /b 1
    )
)
if not defined NOGEN (
    for %%g in (%GENS%) do (
        "python.exe" -B "%PORT%\gen\%%g.py" >"%B%\gen-%%g.log" 2>&1
        if errorlevel 1 (
            type "%B%\gen-%%g.log"
            echo BUILD_ERROR=gen\%%g.py failed
            exit /b 1
        )
    )
    "python.exe" -B "%PORT%\gen\dos\registry.py" gen >"%B%\gen-registry.log" 2>&1
    if errorlevel 1 (
        type "%B%\gen-registry.log"
        echo BUILD_ERROR=gen\dos\registry.py failed
        exit /b 1
    )
    rem OPT-GFX-PC98-03: present\dos\pdos_p98pins.c from tests\pc98-files.txt
    "python.exe" -B "%PORT%\gen\dos\p98pins.py" gen >"%B%\gen-p98pins.log" 2>&1
    if errorlevel 1 (
        type "%B%\gen-p98pins.log"
        echo BUILD_ERROR=gen\dos\p98pins.py failed
        exit /b 1
    )
    rem MODERN-52: present\dosx, the DOS profile's EGA and PC-98 instances of present\dos
    "python.exe" -B "%PORT%\gen\dos\instances.py" gen >"%B%\gen-instances.log" 2>&1
    if errorlevel 1 (
        type "%B%\gen-instances.log"
        echo BUILD_ERROR=gen\dos\instances.py failed
        exit /b 1
    )
)

rem `fast`: the interim build (above; tests\harness\fastbuild.py reads this environment)
if defined FAST (
    "python.exe" -B "%PORT%\tests\harness\fastbuild.py"
    if errorlevel 1 exit /b 1
    echo BUILD_OK variant=%VARIANT% out="%OUT%" mode=fast
    exit /b 0
)

set "TIDY=%VCINSTALLDIR%Tools\Llvm\x64\bin\clang-tidy.exe"
set "TIDYCHECKS=-*,clang-diagnostic-*,modernize-use-nullptr"
if not exist "%TIDY%" (
    echo BUILD_ERROR=clang-tidy not found at "%TIDY%"
    exit /b 2
)
"%TIDY%" --list-checks --checks=%TIDYCHECKS% > "%B%\tidy-checks%LT%.txt" 2>&1
findstr /c:"No checks enabled" "%B%\tidy-checks%LT%.txt" >nul && (
    echo BUILD_ERROR=clang-tidy reports no checks enabled
    exit /b 2
)
if defined ALL (
    "python.exe" -B "%PORT%\tests\harness\testpar.py" build-all "%~f0"
    if errorlevel 1 (
        echo BUILD_ERROR=build.cmd all: a variant failed, see build\build-all-VARIANT.log
        exit /b 1
    )
    echo BUILD_ALL_OK variants=Checked,CheckedNoObs,Release
    exit /b 0
)

set /a NFILES=0
rem the portable objects go to a linker response file: their list exceeds cmd's 8191-character
rem command line once all units are ported
set "RSP=%B%\portable-%VARIANT%.rsp"
if exist "%RSP%" del /q "%RSP%"
for %%f in (%PORTSRC%) do (
    if exist "%%~f" (
        set /a NFILES+=1
        cl %CFLAGS% /std:c11 %INCS% /Fo"%OBJ%\c11\%%~nf.obj" /Fd"%OBJ%\c11\vc.pdb" "%%~f" >"%B%\cl-c11%LT%.log" 2>&1
        if errorlevel 1 (
            type "%B%\cl-c11%LT%.log"
            echo BUILD_ERROR=/std:c11 failed for %%~f
            exit /b 1
        )
        cl %CFLAGS% /std:c17 %INCS% /Fo"%OBJ%\c17\%%~nf.obj" /Fd"%OBJ%\c17\vc.pdb" "%%~f" >"%B%\cl-c17%LT%.log" 2>&1
        if errorlevel 1 (
            type "%B%\cl-c17%LT%.log"
            echo BUILD_ERROR=/std:c17 failed for %%~f
            exit /b 1
        )
        "%TIDY%" --quiet --checks=%TIDYCHECKS% --warnings-as-errors=* "%%~f" -- -std=c99 -pedantic -Wall -Wextra -I"%PORT%\platform\w16" -I"%PORT%\present" -I"%PORT%\present\map" -I"%PORT%\res" -I"%PORT%\rt" -I"%PORT%\core" -I"%PORT%\core\gen" -I"%PORT%\third_party\mt32emu-config" %DEFS:/D=-D% >"%B%\tidy%LT%.log" 2>&1
        if errorlevel 1 (
            type "%B%\tidy%LT%.log"
            echo BUILD_ERROR=C99 parse failed for %%~f
            exit /b 1
        )
        >>"%RSP%" echo "%OBJ%\c17\%%~nf.obj"
    )
)
echo portable sources checked: !NFILES! (c11, c17, c99 parse)
rem libmt32emu (above): its objects into mt32emu.lib, named last in the response file
if exist "%OBJ%\mt32emu\*.obj" del /q "%OBJ%\mt32emu\*.obj"
if exist "%MT32LIB%" del /q "%MT32LIB%"
for %%f in (%MT32SRC%) do (
    cl %CXXFLAGS% %CXXINCS% /Fo"%OBJ%\mt32emu\%%~nf.obj" /Fd"%OBJ%\mt32emu\vc.pdb" "%%~f" >"%B%\cl-mt32emu%LT%.log" 2>&1
    if errorlevel 1 (
        type "%B%\cl-mt32emu%LT%.log"
        echo BUILD_ERROR=libmt32emu source %%~nxf failed to compile
        exit /b 1
    )
)
lib /nologo /OUT:"%MT32LIB%" "%OBJ%\mt32emu\*.obj" >"%B%\lib-mt32emu%LT%.log" 2>&1
if errorlevel 1 (
    type "%B%\lib-mt32emu%LT%.log"
    echo BUILD_ERROR=lib failed for mt32emu.lib
    exit /b 1
)
>>"%RSP%" echo "%MT32LIB%"
echo libmt32emu compiled into mt32emu.lib

rem ---- headless back end and tests -------------------------------------------------------
rem a failed compile must not leave an older test program behind
if exist "%OUT%\test_*.exe" del /q "%OUT%\test_*.exe"
cl %CFLAGS% /std:c17 %INCS% /Fo"%OBJ%\host\host_headless.obj" /Fd"%OBJ%\host\vc.pdb" "%PORT%\tests\headless\host_headless.c" >"%B%\cl-host%LT%.log" 2>&1 || (type "%B%\cl-host%LT%.log" & exit /b 1)
for %%t in ("%PORT%\tests\test_*.c") do (
    cl %CFLAGS% /std:c17 %INCS% /Fo"%OBJ%\host\%%~nt.obj" /Fd"%OBJ%\host\vc.pdb" "%%~t" >"%B%\cl-test%LT%.log" 2>&1
    if errorlevel 1 (
        type "%B%\cl-test%LT%.log"
        echo BUILD_ERROR=test %%~nt failed to compile
        exit /b 1
    )
    link %LFLAGS% /SUBSYSTEM:CONSOLE /OUT:"%OUT%\%%~nt.exe" "%OBJ%\host\%%~nt.obj" "%OBJ%\host\host_headless.obj" @"%RSP%" >"%B%\link%LT%.log" 2>&1
    if errorlevel 1 (
        type "%B%\link%LT%.log"
        echo BUILD_ERROR=link failed for %%~nt
        exit /b 1
    )
    if not exist "%OUT%\%%~nt.exe" (
        type "%B%\link%LT%.log"
        echo BUILD_ERROR=link produced no %%~nt.exe
        exit /b 1
    )
)
rem ---- the harness (Checked and Asan: its step watchdog counts the statement markers and API
rem calls that only the checked definitions report; DESIGN.md 9): the translated core, and the
rem phase-2 stub core that `--core stub` runs in place of the game's WinMain.
if exist "%OUT%\civ_harness.exe" del /q "%OUT%\civ_harness.exe"
if /i not "%VARIANT%"=="Release" (
    for %%h in (harness harness_main stub_core) do (
        cl %CFLAGS% /std:c17 %INCS% /Fo"%OBJ%\host\%%h.obj" /Fd"%OBJ%\host\vc.pdb" "%PORT%\tests\headless\%%h.c" >"%B%\cl-harness%LT%.log" 2>&1
        if errorlevel 1 (
            type "%B%\cl-harness%LT%.log"
            echo BUILD_ERROR=harness source %%h failed to compile
            exit /b 1
        )
    )
    link %LFLAGS% /STACK:16777216 /SUBSYSTEM:CONSOLE /OUT:"%OUT%\civ_harness.exe" "%OBJ%\host\harness_main.obj" "%OBJ%\host\harness.obj" "%OBJ%\host\stub_core.obj" "%OBJ%\host\host_headless.obj" @"%RSP%" >"%B%\link%LT%.log" 2>&1
    if errorlevel 1 (
        type "%B%\link%LT%.log"
        echo BUILD_ERROR=link failed for civ_harness
        exit /b 1
    )
    if not exist "%OUT%\civ_harness.exe" (
        type "%B%\link%LT%.log"
        echo BUILD_ERROR=link produced no civ_harness.exe
        exit /b 1
    )
)
rem ---- the Win32 back end (phase 5, prompt 5.5): civ64.exe over platform\win32, and the
rem Win32-headless tests (tests\win32\test_*.c, linked with the Win32 back end, no visible window).
if exist "%OUT%\civ64.exe" del /q "%OUT%\civ64.exe"
if exist "%OUT%\w32_*.exe" del /q "%OUT%\w32_*.exe"
if not exist "%OBJ%\win32" mkdir "%OBJ%\win32"
for %%w in (%W32SRC%) do (
    cl %CFLAGS% /std:c17 %INCS% /Fo"%OBJ%\win32\%%~nw.obj" /Fd"%OBJ%\win32\vc.pdb" "%%~w" >"%B%\cl-win32%LT%.log" 2>&1
    if errorlevel 1 (
        type "%B%\cl-win32%LT%.log"
        echo BUILD_ERROR=win32 source %%~nw failed to compile
        exit /b 1
    )
)
rem the application icon and the version information 1.0 (win64\civ64.rc: the user's icon file and
rem civ64's own strings, not original game data)
rc /nologo /fo "%OBJ%\win32\civ64.res" "%PORT%\win64\civ64.rc" >"%B%\rc-civ64%LT%.log" 2>&1
if errorlevel 1 (
    type "%B%\rc-civ64%LT%.log"
    echo BUILD_ERROR=rc failed for civ64.rc
    exit /b 1
)
link %LFLAGS% /STACK:16777216 /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /MANIFEST:EMBED /MANIFESTINPUT:"%PORT%\win64\civ64.manifest" /OUT:"%OUT%\civ64.exe" "%OBJ%\win32\civ64_main.obj" "%OBJ%\win32\civ64_game.obj" "%OBJ%\win32\civ64_start.obj" "%OBJ%\win32\civ64_cfg.obj" "%OBJ%\win32\civ64_locate.obj" "%OBJ%\win32\host_win32.obj" "%OBJ%\win32\civ64.res" @"%RSP%" %W32LIBS% >"%B%\link-civ64%LT%.log" 2>&1
if errorlevel 1 (
    type "%B%\link-civ64%LT%.log"
    echo BUILD_ERROR=link failed for civ64
    exit /b 1
)
if not exist "%OUT%\civ64.exe" (
    type "%B%\link-civ64%LT%.log"
    echo BUILD_ERROR=link produced no civ64.exe
    exit /b 1
)
for %%t in ("%PORT%\tests\win32\test_*.c") do (
    cl %CFLAGS% /std:c17 %INCS% /Fo"%OBJ%\win32\%%~nt.obj" /Fd"%OBJ%\win32\vc.pdb" "%%~t" >"%B%\cl-win32%LT%.log" 2>&1
    if errorlevel 1 (
        type "%B%\cl-win32%LT%.log"
        echo BUILD_ERROR=win32 test %%~nt failed to compile
        exit /b 1
    )
    link %LFLAGS% /STACK:16777216 /SUBSYSTEM:CONSOLE /OUT:"%OUT%\w32_%%~nt.exe" "%OBJ%\win32\%%~nt.obj" "%OBJ%\win32\civ64_start.obj" "%OBJ%\win32\civ64_cfg.obj" "%OBJ%\win32\civ64_locate.obj" "%OBJ%\win32\host_win32.obj" @"%RSP%" %W32LIBS% >"%B%\link%LT%.log" 2>&1
    if errorlevel 1 (
        type "%B%\link%LT%.log"
        echo BUILD_ERROR=link failed for win32 test %%~nt
        exit /b 1
    )
)
echo BUILD_OK variant=%VARIANT% out="%OUT%"
exit /b 0
