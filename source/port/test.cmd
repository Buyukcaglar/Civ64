@echo off
rem test.cmd - civ64 headless tests (x64-port-prompt.md 5.0, 7).  Run by full path after build.cmd:
rem     cmd /c <civ64>\source\port\test.cmd [checked [noobs]|asan] [serial|parallel]
rem (`checked noobs`: the CheckedNoObs build, CIV_OBSERVER=0; extension D3)
rem
rem Unit CY (docs\ext-CY-record.md): the tests form the sections listed below in their sequential
rem order.  By default (`parallel`; for asan only when `parallel` is given) tests\harness\testpar.py
rem runs each section as `test.cmd --section NAME VARIANT` at the same time as others: a section
rem only after the sections named by its after=, at most CIV_TEST_BUDGET (default 20) processes by
rem the sections' cpu= counts.  Each section's output goes to build\test\<variant>\sections\NAME.log
rem and is printed unchanged in the list order; TESTS_OK only when every section passed,
rem TESTS_FAILED=n the sum of their failures, as before.  `serial` runs the sections one after
rem another in the list order inside this cmd: the order and the output of test.cmd before unit CY.
rem
rem Adding a section (a unit's new tests): one line in the list below at the section's place in the
rem sequential order, of the form   rem @section NAME [after=NAME,...] [cpu=N] [est=SECONDS]
rem (at the start of the line), and its commands under the label :sec_NAME ended by `goto :eof`,
rem with the variables PORT, B, VARIANT, OUT, T and PY and `set /a FAILED+=1` per failure; a block
rem for some variants only tests VARIANT itself (if /i "%VARIANT%"=="Checked" ( ... )).  after=
rem names the earlier sections whose outputs the new one reads or whose run, output or work files
rem it shares (after=* every earlier section); cpu=N when it runs N processes at once (a Python
rem pool); est= its time in seconds on this machine (start order only).  Keep this file's CRLF line
rem endings (cmd's label search needs them; testpar.py check refuses LF-only lines).  A unit's
rem block may keep its delimiting comments, e.g. "extension D4c1 (begin)" .. "(end)", around both
rem its list line and its label block.
if /i "%~1"=="--section" goto :section_entry
call "%~dp0..\..\scripts\Setup-Msvc.cmd" || exit /b 2
setlocal EnableDelayedExpansion
set "SELF=%~f0"
set "PORT=%~dp0"
set "PORT=%PORT:~0,-1%"
set "B=%PORT%\build"
set "VARIANT=Release"
if /i "%~1"=="checked" set "VARIANT=Checked"
if /i "%~1"=="checked" if /i "%~2"=="noobs" set "VARIANT=CheckedNoObs"
if /i "%~1"=="asan" set "VARIANT=Asan"
set "MODE=parallel"
if /i "%VARIANT%"=="Asan" set "MODE=serial"
for %%a in (%*) do (
    if /i "%%~a"=="serial" set "MODE=serial"
    if /i "%%~a"=="parallel" set "MODE=parallel"
)
set "OUT=%B%\x64\%VARIANT%"
set "T=%B%\test\%VARIANT%"
if not exist "%T%" mkdir "%T%"
rem AddressSanitizer runtime for the /fsanitize=address test builds
set "PATH=%VCToolsInstallDir%bin\Hostx64\x64;%PATH%"
set "PY=python.exe"
set /a FAILED=0

if not exist "%B%\gamedata\civ.exe" (
    echo TEST_ERROR=build\gamedata\civ.exe missing; create it from original\CIVWIN with hash verification
    exit /b 2
)
rem extension D2: test_dos, w32_test_dos_host, registry.py and nodos.py read the DOS copy (never write it)
if not exist "%B%\dosdata\CIV.EXE" (
    echo TEST_ERROR=build\dosdata\CIV.EXE missing; copy Civilization for DOS there with hash verification
    exit /b 2
)

rem every test source must have its program (build.cmd deletes stale ones before compiling)
for %%s in ("%PORT%\tests\test_*.c") do (
    if not exist "%OUT%\%%~ns.exe" (
        echo TEST_ERROR=%%~ns.exe missing: build.cmd did not build it
        set /a FAILED+=1
    )
)

rem function coverage of the checked builds (host_coverage): fresh files for this run
if /i not "%VARIANT%"=="Release" if exist "%OUT%\coverage-*.txt" del /q "%OUT%\coverage-*.txt"

rem ---- the sections, in their sequential order ----
rem @section unit est=70
rem @section d2_registry est=6
rem @section d2_nodos est=340
rem @section harness_stub est=3
rem @section gate3b est=25
rem @section uninit est=60
rem @section scenarios est=170
rem @section p4tests est=150
rem @section d3a_obs_tables est=2
rem @section d3a_obs_lint est=2
rem @section d4a_pdos_scene est=2
rem ---- extension D4c1 (begin) ----
rem @section d4c1_adapters est=3
rem ---- extension D4c1 (end) ----
rem @section ext_p0 cpu=8 est=900
rem @section ext_frames cpu=8 est=110
rem @section ext_timeline cpu=7 est=60
rem @section ext_continue cpu=8 est=90
rem ---- extension UX3 (begin) ----
rem @section ux3_aspect cpu=6 est=20
rem ---- extension UX3 (end) ----
rem ---- extension BS (begin) ----
rem @section bs1_assets cpu=2 est=25
rem @section bs2_mirror after=bs1_assets cpu=4 est=20
rem @section bs3_timeline cpu=5 est=70
rem ---- extension BS (end) ----
rem @section ext_adapt cpu=8 est=120
rem ---- extension SL (begin) ----
rem @section ext_slots cpu=8 est=45
rem ---- extension SL (end) ----
rem ---- extension TLD (begin) ----
rem @section ext_tld cpu=7 est=60
rem ---- extension TLD (end) ----
rem ---- extension FCE (begin) ----
rem @section ext_fce cpu=8 est=20
rem ---- extension FCE (end) ----
rem ---- KEYPAD-NAV (begin) ----
rem @section ext_keypad cpu=4 est=130
rem ---- KEYPAD-NAV (end) ----
rem ---- extension DBL (begin) ----
rem @section ext_dbl cpu=3 est=20
rem ---- extension DBL (end) ----
rem ---- extension WL (begin) ----
rem @section ext_wl cpu=2 est=90
rem ---- extension WL (end) ----
rem ---- MODERN-37 (begin) ----
rem @section ext_hskip cpu=2 est=40
rem ---- MODERN-37 (end) ----
rem @section ext_mirror after=ext_p0,uninit cpu=4 est=140
rem @section ext_replay after=ext_p0 est=2
rem @section ext_zoom cpu=8 est=1250
rem @section trace est=2
rem @section coverage after=* est=1

if /i "%MODE%"=="serial" (
    "%PY%" -B "%PORT%\tests\harness\testpar.py" check "%SELF%" || set /a FAILED+=1
    for /f "tokens=3" %%s in ('findstr /b /i /c:"rem @section " "%SELF%"') do call :sec_%%s
) else (
    "%PY%" -B "%PORT%\tests\harness\testpar.py" sections "%SELF%" %VARIANT% "%T%\sections"
    set /a FAILED+=!ERRORLEVEL!
)

if !FAILED! NEQ 0 (
    echo TESTS_FAILED=!FAILED!
    exit /b 1
)
echo TESTS_OK variant=%VARIANT%
exit /b 0

rem ---- one section, run by tests\harness\testpar.py: test.cmd --section NAME VARIANT; its
rem      environment (MSVC, PATH) is the calling test.cmd's; ends with the line testpar.py reads ----
:section_entry
setlocal EnableDelayedExpansion
set "SECTION=%~2"
set "VARIANT=%~3"
set "PORT=%~dp0"
set "PORT=%PORT:~0,-1%"
set "B=%PORT%\build"
set "OUT=%B%\x64\%VARIANT%"
set "T=%B%\test\%VARIANT%"
set "PY=python.exe"
if not exist "%T%" mkdir "%T%"
set /a FAILED=0
call :sec_%SECTION%
echo @@CY_END %SECTION% !FAILED!
exit /b !FAILED!

rem ==== the sections ====

:sec_unit
echo [test_ne]
"%OUT%\test_ne.exe" "%B%\gamedata\civ.exe" "%T%\ne.jsonl" || set /a FAILED+=1
if exist "%PORT%\tests\check_ne.py" "%PY%" -B "%PORT%\tests\check_ne.py" "%T%\ne.jsonl" || set /a FAILED+=1

for %%t in ("%OUT%\test_*.exe") do (
    if /i not "%%~nt"=="test_ne" (
        echo [%%~nt]
        "%%~t" "%B%\gamedata" "%T%" || set /a FAILED+=1
    )
)

rem Win32-headless tests of the Win32 back end (phase 5; tests\win32, hidden window)
for %%t in ("%OUT%\w32_test_*.exe") do (
    echo [%%~nt]
    "%%~t" "%B%\gamedata" "%T%" || set /a FAILED+=1
)
goto :eof

rem ---- extension D2 (ext-d1-draft-E.md E.13.4, E.13.5): the registry and cut-table check against the
rem      DOS listings and the goldens, and no DOS byte in the port tree or this variant's binaries ----
:sec_d2_registry
echo [D2: registry.py check]
"%PY%" -B "%PORT%\gen\dos\registry.py" check > "%T%\registry-check.txt" 2>&1 || (
    type "%T%\registry-check.txt"
    set /a FAILED+=1
)
findstr /b /c:"REGISTRY_" "%T%\registry-check.txt"
goto :eof

:sec_d2_nodos
echo [D2: nodos.py check --variant %VARIANT%]
"%PY%" -B "%PORT%\gen\dos\nodos.py" check --variant %VARIANT% > "%T%\nodos.txt" 2>&1 || (
    type "%T%\nodos.txt"
    set /a FAILED+=1
)
findstr /b /c:"NODOS_" "%T%\nodos.txt"
goto :eof

rem ---- phase-2 gate: the harness runs the stub core (Checked and Asan builds; DESIGN.md 9) ----
:sec_harness_stub
if /i not "%VARIANT%"=="Release" (
    set "H=%OUT%\civ_harness.exe"
    set "HR=%B%\run"
    set "HO=%B%\harness\%VARIANT%"
    set "HP=h-%VARIANT%"
    if not exist "!H!" (
        echo TEST_ERROR=civ_harness.exe missing
        set /a FAILED+=1
    )
    if not exist "!HR!" mkdir "!HR!"
    if not exist "!HO!" mkdir "!HO!"
    rem each run needs a fresh run directory: remove this script's previous ones
    for %%d in (normal normal2 boot input overflow hang vtime oob oob2 dos dosflip) do (
        if exist "!HR!\!HP!-%%d" rd /s /q "!HR!\!HP!-%%d"
        if exist "!HO!\%%d" rd /s /q "!HO!\%%d"
    )
    set "HC=--gamedata "%B%\gamedata" --datetime "1992-01-01 12:00:00" --core stub"
    echo [harness: stub core, normal run]
    "!H!" !HC! --run "!HR!\!HP!-normal" --out "!HO!\normal" --boot-units 1234 --checkpoint stub-pumped=1008:F070 --expect EXIT --expect-code 0 || set /a FAILED+=1
    echo [harness: same inputs, second run]
    "!H!" !HC! --run "!HR!\!HP!-normal2" --out "!HO!\normal2" --boot-units 1234 --checkpoint stub-pumped=1008:F070 --expect EXIT --expect-code 0 || set /a FAILED+=1
    "!H!" --compare "!HO!\normal\stub-pumped.snap" "!HO!\normal2\stub-pumped.snap" --expect-equal || set /a FAILED+=1
    "!H!" --compare "!HO!\normal\exit.snap" "!HO!\normal2\exit.snap" --expect-equal || set /a FAILED+=1
    echo [harness: the DOS asset store active before the run, D2 P0 at the stub core]
    "!H!" !HC! --run "!HR!\!HP!-dos" --out "!HO!\dos" --boot-units 1234 --checkpoint stub-pumped=1008:F070 --dos-data "%B%\dosdata" --expect EXIT --expect-code 0 || set /a FAILED+=1
    findstr /b /c:"dos_assets status 0 files 158 " "!HO!\dos\dos-assets.log" || set /a FAILED+=1
    "!H!" --compare "!HO!\normal\stub-pumped.snap" "!HO!\dos\stub-pumped.snap" --expect-equal || set /a FAILED+=1
    "!H!" --compare "!HO!\normal\exit.snap" "!HO!\dos\exit.snap" --expect-equal || set /a FAILED+=1
    echo [harness: FONTS.CV changed in memory: the store refuses, the run is unchanged]
    "!H!" !HC! --run "!HR!\!HP!-dosflip" --out "!HO!\dosflip" --boot-units 1234 --checkpoint stub-pumped=1008:F070 --dos-data "%B%\dosdata" --dos-inject FONTS.CV:flip --expect EXIT --expect-code 0 || set /a FAILED+=1
    findstr /b /c:"failed_file FONTS.CV" "!HO!\dosflip\dos-assets.log" || set /a FAILED+=1
    "!H!" --compare "!HO!\normal\exit.snap" "!HO!\dosflip\exit.snap" --expect-equal || set /a FAILED+=1
    echo [harness: another boot offset]
    rem the boot offset reaches the image only through the MSG time (g_msg+10, GetTickCount at
    rem retrieval); the TIMERPROC dwTime it also changes lies on the masked emulated stack
    "!H!" !HC! --run "!HR!\!HP!-boot" --out "!HO!\boot" --boot-units 31000 --expect EXIT --expect-code 0 || set /a FAILED+=1
    "!H!" --compare "!HO!\normal\exit.snap" "!HO!\boot\exit.snap" --expect-differ || set /a FAILED+=1
    "!H!" --compare "!HO!\normal\exit.snap" "!HO!\boot\exit.snap" --mask --expect-only g_msg+10:4 || set /a FAILED+=1
    echo [harness: mask of the run-time library's selector and handle words]
    rem altered selector/handle bytes vanish under the mask; altered offset bytes do not
    set "SN=!HO!\normal\exit.snap"
    "%PY%" -B "%PORT%\tests\harness\snapmod.py" "!SN!" "!HO!\normal\rtl-sel.snap" _psp+0 _psp+1 _hInstance+1 _envseg+0 g_subHeap+2 g_subHeap+3 _streams+0x0A _streams+0x0F _streams+0x18B tzname+2 tzname+7 _atexittbl+2 _atexittbl+0x7F @heap+2 @heap+3 @heap+6 @heap+7 || set /a FAILED+=1
    "!H!" --compare "!SN!" "!HO!\normal\rtl-sel.snap" --expect-differ || set /a FAILED+=1
    "!H!" --compare "!SN!" "!HO!\normal\rtl-sel.snap" --mask --expect-equal || set /a FAILED+=1
    "%PY%" -B "%PORT%\tests\harness\snapmod.py" "!SN!" "!HO!\normal\rtl-off.snap" _streams+0x08 tzname+0 || set /a FAILED+=1
    "!H!" --compare "!SN!" "!HO!\normal\rtl-off.snap" --mask --expect-only _streams+8:1,tzname+0:1 || set /a FAILED+=1
    "%PY%" -B "%PORT%\tests\harness\snapmod.py" "!SN!" "!HO!\normal\heap-off.snap" @heap+0 || set /a FAILED+=1
    "!H!" --compare "!SN!" "!HO!\normal\heap-off.snap" --mask --expect-differ || set /a FAILED+=1
    echo [harness: scripted input]
    "!H!" !HC! --run "!HR!\!HP!-input" --out "!HO!\input" --stub-mode input --script "%PORT%\tests\harness\input.script" --expect EXIT --expect-code 3 || set /a FAILED+=1
    echo [harness: input queue overflow]
    "!H!" !HC! --run "!HR!\!HP!-overflow" --out "!HO!\overflow" --stub-mode input --script "%PORT%\tests\harness\overflow.script" --expect EXIT --expect-code 120 --expect-dropped 1 || set /a FAILED+=1
    echo [harness: step watchdog]
    "!H!" !HC! --run "!HR!\!HP!-hang" --out "!HO!\hang" --stub-mode hang --max-steps 200000 --expect WATCHDOG --expect-site 1008:F0F0 || set /a FAILED+=1
    echo [harness: virtual-time watchdog]
    "!H!" !HC! --run "!HR!\!HP!-vtime" --out "!HO!\vtime" --stub-mode input --max-virtual-ms 3000 --expect WATCHDOG --expect-site 1008:F0C0 || set /a FAILED+=1
    echo [harness: out-of-range record outside the allowlist fails the run]
    "!H!" !HC! --run "!HR!\!HP!-oob" --out "!HO!\oob" --stub-mode oob --oob-allowlist "%PORT%\tests\harness\oob-none.txt" --expect EXIT --expect-code 0 > "!HO!\oob.txt" 2>&1 && set /a FAILED+=1
    type "!HO!\oob.txt"
    findstr /c:"HARNESS_OOB_UNLISTED site 1008:F0E0" "!HO!\oob.txt" >nul || set /a FAILED+=1
    echo [harness: out-of-range record in the allowlist]
    "!H!" !HC! --run "!HR!\!HP!-oob2" --out "!HO!\oob2" --stub-mode oob --oob-allowlist "%PORT%\tests\harness\oob-stub.txt" --expect EXIT --expect-code 0 || set /a FAILED+=1
)
goto :eof

rem ---- phase-3b gate: scripted game scenarios S2, S2b, S2c, S3 with the checkpoint state reference
rem      and repeated runs (checked and ASan builds; tests\harness\gate3b.py, gate3b-golden.txt) ----
:sec_gate3b
if /i not "%VARIANT%"=="Release" (
    echo [phase-3b scenarios: load/save, stale tail, new game to turn 5; checkpoint state and repeats]
    "%PY%" -B "%PORT%\tests\harness\gate3b.py" %VARIANT% || set /a FAILED+=1
)
goto :eof

rem ---- rule 6.6 UNINIT probes: S2, S3 and the soaks S4/S5 (checked build; tests\harness\uninit.py) ----
rem      (and CheckedNoObs, whose G-1 run includes these runs: extension D3)
:sec_uninit
set "UNINIT="
if /i "%VARIANT%"=="Checked" set "UNINIT=1"
if /i "%VARIANT%"=="CheckedNoObs" set "UNINIT=1"
if defined UNINIT (
    echo [rule 6.6 probes: UNINIT last writers in S2, S3 and the soaks S4/S5 to the end of the game]
    "%PY%" -B "%PORT%\tests\harness\uninit.py" %VARIANT% || set /a FAILED+=1
)
goto :eof

rem ---- phase 4: the FEATURES scenarios (P4-8) and the section-7 tests (P4-9), harness variants ----
:sec_scenarios
if /i not "%VARIANT%"=="Release" (
    echo [phase-4 scenarios: every FEATURES.md row reached headless]
    "%PY%" -B "%PORT%\tests\harness\scenarios.py" %VARIANT% || set /a FAILED+=1
)
goto :eof

:sec_p4tests
if /i not "%VARIANT%"=="Release" (
    echo [phase-4 tests: fonts, boot offsets, TickCount wrap, Find City order, civ.prf, C1 bytes]
    "%PY%" -B "%PORT%\tests\harness\p4tests.py" %VARIANT% || set /a FAILED+=1
)
goto :eof

rem ---- extension D3a (ext-d1-draft-A.md 4.3, 6.2): the generated probe and call-site tables against
rem      the inventory, the FrameDescs and the listings, and the observer lint over present ----
:sec_d3a_obs_tables
echo [D3a: obs_tables.py --check]
"%PY%" -B "%PORT%\gen\obs_tables.py" --check > "%T%\obs-tables.txt" 2>&1 || (
    type "%T%\obs-tables.txt"
    set /a FAILED+=1
)
findstr /b /c:"OBS_TABLES_" "%T%\obs-tables.txt"
goto :eof

:sec_d3a_obs_lint
echo [D3a: obs_lint.py]
"%PY%" -B "%PORT%\tests\harness\obs_lint.py" > "%T%\obs-lint.txt" 2>&1 || (
    type "%T%\obs-lint.txt"
    set /a FAILED+=1
)
findstr /b /c:"OBS_LINT_" "%T%\obs-lint.txt"
goto :eof

rem ---- extension D4a (ext-d1-draft-B.md 9.1, 10.1): the DOS profile's scene table and font map against
rem      DOS-PROFILE.md 1.1..1.5, 1.8 and 2.4 (read-only; the keys, call sites and phases are obs_lint's) ----
:sec_d4a_pdos_scene
echo [D4a: pdos_scene_check.py]
"%PY%" -B "%PORT%\tests\harness\pdos_scene_check.py" > "%T%\pdos-scene-check.txt" 2>&1 || (
    type "%T%\pdos-scene-check.txt"
    set /a FAILED+=1
)
findstr /b /c:"PASS pdos_scene_check" /c:"FAIL pdos_scene_check" "%T%\pdos-scene-check.txt"
goto :eof

rem ---- extension D4c1 (begin): the adapter table present/dos/pdos_adapt_tab.c against its constants
rem      and DOS-PROFILE.md 1.7.2, the generated version-2 section (gen/dos/adapters.py, read-only) ----
:sec_d4c1_adapters
echo [D4c1: adapters.py check]
"%PY%" -B "%PORT%\gen\dos\adapters.py" check > "%T%\adapters-check.txt" 2>&1 || (
    type "%T%\adapters-check.txt"
    set /a FAILED+=1
)
findstr /b /c:"ADAPT_" "%T%\adapters-check.txt"
goto :eof
rem ---- extension D4c1 (end) ----

rem ---- extension D3 (ext-d1-draft-A.md 13.1, 13.2, 13.4): the 7.3 P0 runner (the scenarios and gate3b's
rem      S2..S3 with the DOS profile, switching and presentation commands: V0..V3, V6; D3b2's V7: the
rem      player's chords through the 7.8 host input; the CheckedNoObs build: V5 against the Checked V0
rem      outputs of the preceding `test.cmd checked`, and the CIV_OBSERVER=0 refusal of the zoom),
rem      the 7.4 frame determinism and the 7.8 chord pair (ext_adapt.py: S3 in host form without and
rem      with chords); extension M (ext-d1-draft-D.md 16.4, 16.5): V4 (the map zoom at 1920x1440) and
rem      ext_adapt.py's zoom chords, wheel, ring and in-view click runs; extension D6d (16.4 and 16.5
rem      in the DOS profile): V4d (V4 with --dos-data build\dosdata --switch-every 997) and
rem      ext_adapt.py's zoomkeys-dos and ring-dos ----
rem      (unit CY: ext_p0, ext_frames, ext_mirror and ext_zoom all write build\p0\scripts and
rem      build\p0\saves at their start: with CIV_TESTPAR=1 ext_p0.py rewrites a file only when it
rem      changes, by a rename; ext_mirror reads ext_p0's Checked V0 outputs and uninit's soaks)
:sec_ext_p0
if /i "%VARIANT%"=="Checked" (
    echo [D3, M, BS3, D6d, WL: ext_p0.py Checked: the 7.3 P0 runner, V0 V1 V2 V3 V4 V4d V6 V7 V8 V8s V9 V9d V9t]
    "%PY%" -B "%PORT%\tests\harness\ext_p0.py" Checked > "%T%\ext-p0.txt" 2>&1 || (
        type "%T%\ext-p0.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"P0_" "%T%\ext-p0.txt"
)
if /i "%VARIANT%"=="CheckedNoObs" (
    echo [D3, M, WL: ext_p0.py CheckedNoObs: V5 against the Checked V0 outputs, the zoom and windowless play refused]
    "%PY%" -B "%PORT%\tests\harness\ext_p0.py" CheckedNoObs > "%T%\ext-p0.txt" 2>&1 || (
        type "%T%\ext-p0.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"P0_" "%T%\ext-p0.txt"
)
goto :eof

:sec_ext_frames
if /i "%VARIANT%"=="Checked" (
    echo [D3: ext_frames.py Checked: the 7.4 frame determinism]
    "%PY%" -B "%PORT%\tests\harness\ext_frames.py" Checked > "%T%\ext-frames.txt" 2>&1 || (
        type "%T%\ext-frames.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_FRAMES_" "%T%\ext-frames.txt"
)
goto :eof

:sec_ext_timeline
if /i "%VARIANT%"=="Checked" (
    echo [D4b2b1/D4b2b2/D4b3: ext_timeline.py Checked: the DOS intro, title box and Birth on virtual time, C.15.3 start, T2 switch, key, T6 burn, birth, birth_switch and birth_skip runs, C-9 model goldens; D7o: one D7 entry per scene family]
    "%PY%" -B "%PORT%\tests\harness\ext_timeline.py" Checked --representative > "%T%\ext-timeline.txt" 2>&1 || (
        type "%T%\ext-timeline.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_TIMELINE_" "%T%\ext-timeline.txt"
)
goto :eof

:sec_ext_continue
if /i "%VARIANT%"=="Checked" (
    echo [D4b4, BS4: ext_continue.py Checked: the Birth auto-continue, P0 against the recorded input, no leak into the setup, Windows visible, switches, the Birth synchronisation's end]
    "%PY%" -B "%PORT%\tests\harness\ext_continue.py" Checked > "%T%\ext-continue.txt" 2>&1 || (
        type "%T%\ext-continue.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_CONTINUE_" "%T%\ext-continue.txt"
)
if /i "%VARIANT%"=="CheckedNoObs" (
    echo [D4b4, BS4: ext_continue.py CheckedNoObs: --birth-continue and --birth-sync refused]
    "%PY%" -B "%PORT%\tests\harness\ext_continue.py" CheckedNoObs > "%T%\ext-continue.txt" 2>&1 || (
        type "%T%\ext-continue.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_CONTINUE_" "%T%\ext-continue.txt"
)
goto :eof

rem ---- extension UX3 (begin): "4:3 aspect ratio for 320 x 200 screens", the default again, with the DOS intro,
rem      title box and Birth square (docs\ext-UX3-record.md); extension UX5 (docs\ext-UX5-record.md): only DOS Birth
rem      square, the DOS intro and title menu following the option: ext_aspect.py's DOS flows at 1920x1080 (the Hall of
rem      Fame, a cancelled Load, Customize World, Birth, the setup page; the whole intro with the 4:3 item switched)
rem      against timeline.log's switch points, the pointer's factors, P0 against --aspect square and without the
rem      switches, presented.log at 640x480 identical under 4:3 and square; extension UX5b (docs\ext-UX5b-record.md):
rem      Birth square from its first picture, every show around Birth's start and its setup page fitting its content
rem      (an EARTH Birth ended during the title's fade, the profile chord at both moments) ----
:sec_ux3_aspect
if /i "%VARIANT%"=="Checked" (
    echo [UX3, UX5, UX5b: ext_aspect.py Checked: the 4:3 option's DOS screens, Birth square from its first picture, the intro and title following the option, P0]
    "%PY%" -B "%PORT%\tests\harness\ext_aspect.py" Checked > "%T%\ext-aspect.txt" 2>&1 || (
        type "%T%\ext-aspect.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_ASPECT_" "%T%\ext-aspect.txt"
)
goto :eof
rem ---- extension UX3 (end) ----

rem ---- extension BS (begin): the Birth synchronisation (docs/verify/BRIEF-bs.md 5.2 tests 1, 2, 4..6; test 7 is
rem      ext_p0's V8/V8s, test 8 ext_continue's bs_win, bs_win_replay and nodos).  bs1_assets and bs2_mirror
rem      both write build\bs\scripts at their start: bs2_mirror runs after bs1_assets.  ext_timeline's `bs`
rem      group writes its own scripts (bs_birth, bs_skip), never the base group's ----
:sec_bs1_assets
if /i "%VARIANT%"=="Checked" (
    echo [BS1: ext_bs.py assets Checked: the Birth's pictures, colour tables, bitmaps and captions equal the core's; P0]
    "%PY%" -B "%PORT%\tests\harness\ext_bs.py" assets Checked > "%T%\ext-bs-assets.txt" 2>&1 || (
        type "%T%\ext-bs-assets.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_BS_" "%T%\ext-bs-assets.txt"
)
if /i "%VARIANT%"=="CheckedNoObs" (
    echo [BS1: ext_bs.py assets CheckedNoObs: --bs-check refused]
    "%PY%" -B "%PORT%\tests\harness\ext_bs.py" assets CheckedNoObs > "%T%\ext-bs-assets.txt" 2>&1 || (
        type "%T%\ext-bs-assets.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_BS_" "%T%\ext-bs-assets.txt"
)
goto :eof

:sec_bs2_mirror
if /i "%VARIANT%"=="Checked" (
    echo [BS2: ext_bs.py mirror Checked: the shadow mirror over p4-birth and an EARTH start; P0]
    "%PY%" -B "%PORT%\tests\harness\ext_bs.py" mirror Checked > "%T%\ext-bs-mirror.txt" 2>&1 || (
        type "%T%\ext-bs-mirror.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_BS_" "%T%\ext-bs-mirror.txt"
)
if /i "%VARIANT%"=="CheckedNoObs" (
    echo [BS2: ext_bs.py mirror CheckedNoObs: --bs-mirror refused]
    "%PY%" -B "%PORT%\tests\harness\ext_bs.py" mirror CheckedNoObs > "%T%\ext-bs-mirror.txt" 2>&1 || (
        type "%T%\ext-bs-mirror.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_BS_" "%T%\ext-bs-mirror.txt"
)
goto :eof

:sec_bs3_timeline
if /i "%VARIANT%"=="Checked" (
    echo [BS3: ext_timeline.py Checked --group bs: the Birth synchronisation, W against DOS Birth's marks, captions, P0, switching, the skip's hold, bsgolden]
    "%PY%" -B "%PORT%\tests\harness\ext_timeline.py" Checked --group bs > "%T%\ext-timeline-bs.txt" 2>&1 || (
        type "%T%\ext-timeline-bs.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_TIMELINE_" "%T%\ext-timeline-bs.txt"
)
goto :eof
rem ---- extension BS (end) ----

:sec_ext_adapt
if /i "%VARIANT%"=="Checked" (
    echo [D3, M, D6d: ext_adapt.py Checked: the 7.8 runs, S3 in host form: chords, zoom, wheel, ring, also in the DOS profile; D7o: one D7 pair per scene family]
    "%PY%" -B "%PORT%\tests\harness\ext_adapt.py" Checked --representative > "%T%\ext-adapt.txt" 2>&1 || (
        type "%T%\ext-adapt.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_ADAPT_" "%T%\ext-adapt.txt"
)
goto :eof

rem ---- extension SL (begin): ext_slots.py runs the DOS Save/Load slot screens (docs\ext-SL-record.md):
rem      Load through the DOS title and the slot screen (keys, mouse, Escape, an empty slot, the profile
rem      chord) against the Windows title and the host chooser's answers, and gate3b's S2 with its two
rem      Save Game dialogs answered on the DOS save screen (new, overwritten, cancelled) against the same
rem      answers given to the host chooser: the core trace and the saved files equal ----
:sec_ext_slots
if /i "%VARIANT%"=="Checked" (
    echo [SL: ext_slots.py Checked: the DOS Load and Save slot screens against the host chooser's answers]
    "%PY%" -B "%PORT%\tests\harness\ext_slots.py" Checked > "%T%\ext-slots.txt" 2>&1 || (
        type "%T%\ext-slots.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_SLOTS_" "%T%\ext-slots.txt"
)
goto :eof
rem ---- extension SL (end) ----

rem ---- extension TLD (the user's report of 2026-10-16, "Windows mode, Load a Saved Game has adverse effect
rem      on the title menu."): ext_tld.py runs the title's Load with the host's file dialog (the Windows
rem      graphics at 4:3 and square, cancelled and answered; the DOS slot screen's chord), DOS's slot
rem      screen, gate3b's S2 and the quiz's Auto Save in play: the game's current picture behind the
rem      dialog, the title menu whole after Cancel ----
:sec_ext_tld
if /i "%VARIANT%"=="Checked" (
    echo [TLD: ext_tld.py Checked: the game's current picture behind the host's file dialog]
    "%PY%" -B "%PORT%\tests\harness\ext_tld.py" Checked > "%T%\ext-tld.txt" 2>&1 || (
        type "%T%\ext-tld.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_TLD_" "%T%\ext-tld.txt"
)
goto :eof
rem ---- extension TLD (end) ----

rem ---- extension FCE (docs\ext-FCE-record.md; the user's rule of 2026-10-16: in the DOS graphics, where DOS
rem      has a key for Go Back or Cancel, that key does it): ext_fce.py presses Escape as a real key (host
rem      form, the 7.8 mode) on Find City, a Civilopedia list, the production list and the city name, in the
rem      Windows graphics (the original under Windows 3.1 ignores it: the dialog stays) and in the DOS
rem      graphics (the dialog's own cancel character: the dialog closes) ----
:sec_ext_fce
if /i "%VARIANT%"=="Checked" (
    echo [FCE: ext_fce.py Checked: Escape on the game's list, modal and name dialogs in both graphics]
    "%PY%" -B "%PORT%\tests\harness\ext_fce.py" Checked > "%T%\ext-fce.txt" 2>&1 || (
        type "%T%\ext-fce.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_FCE_" "%T%\ext-fce.txt"
)
goto :eof
rem ---- extension FCE (end) ----

rem ---- KEYPAD-NAV (a player's report: the numeric keypad did not move the highlight of the menus, the setup
rem      lists, Diplomacy's choices and the popups): ext_keypad.py presses the keypad's navigation keys as real
rem      keys (host form, the 7.8 mode) in the three forms a host gives and compares each run with the dedicated
rem      keys' run; text fields, the map and the city screen keep the keypad's digits ----
:sec_ext_keypad
if /i "%VARIANT%"=="Checked" (
    echo [KEYPAD-NAV: ext_keypad.py Checked: the keypad's arrows in the menus, lists and popups of both graphics]
    "%PY%" -B "%PORT%\tests\harness\ext_keypad.py" Checked > "%T%\ext-keypad.txt" 2>&1 || (
        type "%T%\ext-keypad.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_KEYPAD_" "%T%\ext-keypad.txt"
)
goto :eof
rem ---- KEYPAD-NAV (end) ----

rem ---- extension DBL (docs\ext-DBL-record.md; the user's items of 2026-10-17: the DOS units and "End of Turn"
rem      blink faster, as the real DOS game does): ext_dbl.py measures in the DOS graphics the active unit's square,
rem      its small-map square and "End of Turn" changing every 10 VGA frames (142.68 ms, R:0866:0AD6), the Windows
rem      graphics keeping the core's half second, and the same core run in both (P0) ----
:sec_ext_dbl
if /i "%VARIANT%"=="Checked" (
    echo [DBL: ext_dbl.py Checked: the DOS blink's own clock, the Windows blink unchanged, P0]
    "%PY%" -B "%PORT%\tests\harness\ext_dbl.py" Checked > "%T%\ext-dbl.txt" 2>&1 || (
        type "%T%\ext-dbl.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_DBL_" "%T%\ext-dbl.txt"
)
goto :eof
rem ---- extension DBL (end) ----

rem ---- extension WL (docs\ext-WL-record.md; the user's direction of 2026-10-15, windowless play): ext_wl.py's
rem      input pairs, in the Windows and the DOS graphics: host actions at the windowless canvas's points (the bar,
rem      a popup or drop-down, a box's button or row, the World Map, the Status window, the map, a drag leaving its
rem      piece, a gap) against the same actions at the windowed points: the core receives the same input ----
:sec_ext_wl
if /i "%VARIANT%"=="Checked" (
    echo [WL: ext_wl.py Checked: windowless play's input pairs, the canvas's points against the windowed points]
    "%PY%" -B "%PORT%\tests\harness\ext_wl.py" Checked > "%T%\ext-wl.txt" 2>&1 || (
        type "%T%\ext-wl.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"WL_PAIRS_" "%T%\ext-wl.txt"
)
goto :eof
rem ---- extension WL (end) ----

rem ---- MODERN-37 (docs\modern-performance.md 18, item 1): ext_hskip.py: the Amiga, Atari ST and SNES graphics,
rem      hidden, not given the map drawing's probes (forced under the headless clock) against the same run with
rem      them given: a live switch to each after map drawing shows the same frames, the same core run (P0); without
rem      the user build's Civ-Amiga.zip, Civ-AtariST.zip and Civ-SNES.zip it prints EXT_HSKIP_SKIPPED ----
:sec_ext_hskip
if /i "%VARIANT%"=="Checked" (
    echo [HSKIP: ext_hskip.py Checked: the hidden profiles' skipped probes against the run without the skip]
    "%PY%" -B "%PORT%\tests\harness\ext_hskip.py" Checked > "%T%\ext-hskip.txt" 2>&1 || (
        type "%T%\ext-hskip.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"EXT_HSKIP_" "%T%\ext-hskip.txt"
)
goto :eof
rem ---- MODERN-37 (end) ----

rem ---- extension M (ext-d1-draft-D.md 10, 16.2), D6a (M2: 9.1..9.4, 10.1, 10.2) and D6c (14, 10.1 dos-settled):
rem      ext_mirror.py runs the scenarios and S2..S5 with --mirror 2 --dos-data build\dosdata (the map display
rem      model's Windows rule set in the DOS profile's shadow engine, beside its DOS rule set): key, render,
rem      settled, present and dos-settled checks, unexplained 0 and dos_unexplained 0, profiles.log refused 0,
rem      and the core trace against ext_p0's Checked V0 outputs and uninit's soaks ----
:sec_ext_mirror
if /i "%VARIANT%"=="Checked" (
    echo [M, D6a, D6c: ext_mirror.py Checked: 7.5's checks key, render, settled, present and dos-settled under --mirror 2, unexplained 0, scenarios and S2..S5]
    "%PY%" -B "%PORT%\tests\harness\ext_mirror.py" Checked > "%T%\ext-mirror.txt" 2>&1 || (
        type "%T%\ext-mirror.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"MIRROR_" "%T%\ext-mirror.txt"
)
goto :eof

rem ---- extension D6b (ext-d1-draft-B.md 8.1, Choice B8; BRIEF-d6.md D6b): ext_replay.py reads ext_p0's
rem      Checked V1 outputs (--dos-data build\dosdata --graphics dos): the logical replay's target kind and
rem      point against MapLogicalPointToPort 1220:0F2F's result in every run, kinds 1, 2 and 3 each checked
rem      in some run, profiles.log refused 0 ----
:sec_ext_replay
if /i "%VARIANT%"=="Checked" (
    echo [D6b: ext_replay.py Checked: the replay's target kinds against MapLogicalPointToPort in ext_p0's V1 runs]
    "%PY%" -B "%PORT%\tests\harness\ext_replay.py" Checked > "%T%\ext-replay.txt" 2>&1 || (
        type "%T%\ext-replay.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"REPLAY_" "%T%\ext-replay.txt"
)
goto :eof

rem ---- extension M (ext-d1-draft-D.md 16.3) and D6d (16.3 with the DOS profile, 7.4, A-6): ext_zoom.py runs
rem      the scenarios and the soak at levels -1 and +1 in the Windows profile (twice: the goldens), in the
rem      DOS profile (--dos-data build\dosdata --graphics dos: its goldens) and switching (--switch-every
rem      997): determinism, no zoom refused, no refused switch, each profile's layer samples in
rem      profiles.log equal in every run ----
:sec_ext_zoom
if /i "%VARIANT%"=="Checked" (
    echo [M, D6d: ext_zoom.py Checked: the zoomed frames at the named host sizes, levels -1 and +1, goldens, twice; the DOS profile and switching, the layer samples of each profile]
    "%PY%" -B "%PORT%\tests\harness\ext_zoom.py" Checked > "%T%\ext-zoom.txt" 2>&1 || (
        type "%T%\ext-zoom.txt"
        set /a FAILED+=1
    )
    findstr /b /c:"ZOOM_" "%T%\ext-zoom.txt"
)
goto :eof

rem ---- traceability: docs\TRACE.md against functions.json, core headers, rt and findings D1 ----
:sec_trace
echo [TRACE.md: 1,065 functions, adapters, pseudo-intrinsics, imports]
"%PY%" -B "%PORT%\gen\trace.py" --check || set /a FAILED+=1
goto :eof

rem informational: which rt entries ran (build\test\<variant>\coverage.txt); after every other
rem section (the harness and test programs append to build\x64\<variant>\coverage-*.txt)
:sec_coverage
if /i not "%VARIANT%"=="Release" (
    "%PY%" -B "%PORT%\tests\coverage.py" "%OUT%" > "%T%\coverage.txt" || set /a FAILED+=1
    findstr /b /c:"COVERAGE" "%T%\coverage.txt"
)
goto :eof
