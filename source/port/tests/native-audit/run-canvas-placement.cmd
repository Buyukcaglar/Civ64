@echo off
setlocal
if "%~1"=="" (echo Usage: run-canvas-placement.cmd NEW_OUTPUT_DIRECTORY & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
pushd "%OUT%"
for %%N in (amiga atari) do (
    if "%%N"=="amiga" (set "DEF=") else (set "DEF=/DTEST_ATARI=1")
    call :build %%N || (popd & exit /b 2)
    .\canvas-placement-%%N.exe > results-%%N.txt
    if errorlevel 1 (type results-%%N.txt & popd & exit /b 1)
    type results-%%N.txt
)
popd
exit /b 0
:build
cl /nologo /std:c17 /W4 /WX /Gy /Gw /D_CRT_SECURE_NO_WARNINGS /DCIV_OBSERVER=1 %DEF% /I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen" "%~dp0canvas-placement.c" "%PORT%\present\p%1_draw.c" "%PORT%\present\p%1_place.c" "%PORT%\present\frame.c" /Fe:canvas-placement-%1.exe /link /INCREMENTAL:NO /OPT:REF > compile-%1.log 2>&1
if errorlevel 1 (type compile-%1.log & exit /b 2)
exit /b 0
