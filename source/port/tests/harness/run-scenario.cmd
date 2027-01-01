@echo off
rem run-scenario.cmd - a scripted headless game scenario (phase 3b: S2 load/save, S2b/S2c stale
rem tail, S3 new game).  Run by full path after build.cmd [checked|asan]:
rem     cmd /c call <civ64>\source\port\tests\harness\run-scenario.cmd VARIANT RUNID SCRIPT MS [harness options...]
rem VARIANT: Release, Checked or Asan.  RUNID names a fresh run directory build\run\RUNID (the
rem harness refuses an existing one), the outputs build\harness\game\RUNID (run.log, snapshots,
rem console.txt) and the frame dumps build\frames\RUNID (every present from 440 on, final.bmp).
rem SCRIPT: a file name under tests\harness.  MS: the virtual-time watchdog in milliseconds.
rem Further arguments go to civ_harness.exe unchanged (--file-answer, --seed-file, --checkpoint);
rem quote any argument that contains "=" (cmd splits unquoted arguments there).
rem The checked build's out-of-range records are compared with build\cache\oob-allowlist.txt
rem (written by build.cmd); an unlisted record fails the run (exit status 1).
rem CIV_DUMP_STEP (environment, default 1): dump every Nth present only (long soak runs).
call "%~dp0..\..\..\..\scripts\Setup-Msvc.cmd" >nul 2>nul || exit /b 2
setlocal
rem shift below also shifts %0: keep this script's folder first
set "HERE=%~dp0"
set "PORT=%~dp0..\.."
for %%i in ("%PORT%") do set "PORT=%%~fi"
set "B=%PORT%\build"
set "VARIANT=%~1"
set "RUNID=%~2"
set "SCRIPT=%~3"
set "MS=%~4"
if "%MS%"=="" (
    echo usage: run-scenario.cmd VARIANT RUNID SCRIPT MS [harness options...]
    exit /b 2
)
shift
shift
shift
shift
set "EXTRA="
:collect
if "%~1"=="" goto run
set EXTRA=%EXTRA% %1
shift
goto collect
:run
rem AddressSanitizer runtime for the /fsanitize=address build
set "PATH=%VCToolsInstallDir%bin\Hostx64\x64;%PATH%"
if not exist "%B%\harness\game" mkdir "%B%\harness\game"
if not exist "%B%\frames\%RUNID%" mkdir "%B%\frames\%RUNID%"
set "DUMPSTEP=1"
if defined CIV_DUMP_STEP set "DUMPSTEP=%CIV_DUMP_STEP%"
"%B%\x64\%VARIANT%\civ_harness.exe" --gamedata "%B%\gamedata" --run "%B%\run\%RUNID%" --out "%B%\harness\game\%RUNID%" --datetime "1992-01-01 12:00:00" --core game --max-steps 900000000 --max-virtual-ms %MS% --script "%HERE%%SCRIPT%" --dump-frames "%B%\frames\%RUNID%" --dump-step %DUMPSTEP% --dump-from 440 --oob-allowlist "%B%\cache\oob-allowlist.txt" %EXTRA% > "%B%\harness\game\%RUNID%.console.txt" 2>&1
set "RC=%ERRORLEVEL%"
echo exit %RC%
exit /b %RC%
