@echo off
rem run-startup.cmd - the headless start-up scenario (phase 3a gate "headless start-up reaches the
rem title menu"): the game core runs from WinMain through the intro to the title menu and idles
rem there until the virtual-time watchdog.  Run by full path after build.cmd [checked|asan]:
rem     cmd /c call <civ64>\source\port\tests\harness\run-startup.cmd VARIANT RUNID [MS]
rem VARIANT: Release, Checked or Asan.  RUNID names a fresh run directory build\run\RUNID (the
rem harness refuses an existing one), the outputs build\harness\game\RUNID and the frame dumps
rem build\frames\RUNID (every present from 440 on, and final.bmp).  MS: the virtual-time
rem watchdog in milliseconds (default 40000; the title menu is presented at about 21.2 s).
rem The checked build's out-of-range records are compared with build\cache\oob-allowlist.txt
rem (written by build.cmd); an unlisted record fails the run (exit status 1).
call "%~dp0..\..\..\..\scripts\Setup-Msvc.cmd" >nul || exit /b 2
setlocal
set "PORT=%~dp0..\.."
for %%i in ("%PORT%") do set "PORT=%%~fi"
set "B=%PORT%\build"
set "VARIANT=%~1"
set "RUNID=%~2"
set "MS=%~3"
if "%VARIANT%"=="" set "VARIANT=Checked"
if "%RUNID%"=="" (
    echo usage: run-startup.cmd VARIANT RUNID [MS]
    exit /b 2
)
if "%MS%"=="" set "MS=40000"
rem AddressSanitizer runtime for the /fsanitize=address build
set "PATH=%VCToolsInstallDir%bin\Hostx64\x64;%PATH%"
if not exist "%B%\harness\game" mkdir "%B%\harness\game"
if not exist "%B%\frames\%RUNID%" mkdir "%B%\frames\%RUNID%"
"%B%\x64\%VARIANT%\civ_harness.exe" --gamedata "%B%\gamedata" --run "%B%\run\%RUNID%" --out "%B%\harness\game\%RUNID%" --datetime "1992-01-01 12:00:00" --core game --max-steps 20000000 --max-virtual-ms %MS% --dump-frames "%B%\frames\%RUNID%" --dump-step 1 --dump-from 440 --oob-allowlist "%B%\cache\oob-allowlist.txt"
exit /b %ERRORLEVEL%
