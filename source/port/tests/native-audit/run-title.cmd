@echo off
setlocal EnableDelayedExpansion
if "%~1"=="" (echo Usage: run-title.cmd NEW_OUTPUT_DIRECTORY [AMIGA_DIRECTORY] [ATARI_DIRECTORY] & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
set "AMIGA_DATA=%PORT%\..\..\_references\amiga\data"
set "ATARI_DATA=%PORT%\..\..\_references\atarist\data"
if not "%~2"=="" set "AMIGA_DATA=%~f2"
if not "%~3"=="" set "ATARI_DATA=%~f3"
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
set "INCS=/I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen""
for %%N in (amiga atari) do (
    mkdir "%OUT%\%%N"
    pushd "%OUT%\%%N"
    set "DEFS="
    set "DATA=%AMIGA_DATA%"
    if "%%N"=="atari" (set "DEFS=/DTEST_ATARI /FI"%PORT%\present\patari_namespace.h"" & set "DATA=%ATARI_DATA%")
    cl /nologo /std:c17 /W4 /WX /MT /O2 /Gy /Gw /D_CRT_SECURE_NO_WARNINGS !DEFS! %INCS% "%PORT%\tests\native-audit\title.c" "%PORT%\present\p%%N_intro.c" "%PORT%\present\p%%N_assets.c" "%PORT%\present\p%%N_draw.c" "%PORT%\present\p%%N_ui.c" "%PORT%\present\p%%N_fx.c" "%PORT%\present\frame.c" "%PORT%\res\amiga_resource.c" "%PORT%\res\amiga_hunk.c" "%PORT%\res\atari_resource.c" /Fe:title.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
    if errorlevel 1 (type compile.log & popd & exit /b 1)
    .\title.exe "!DATA!" > results.txt
    if errorlevel 1 (type results.txt & popd & exit /b 1)
    type results.txt
    popd
)
exit /b 0
