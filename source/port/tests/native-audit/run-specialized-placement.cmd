@echo off
setlocal EnableDelayedExpansion
if "%~3"=="" (echo Usage: run-specialized-placement.cmd NEW_OUTPUT_DIRECTORY AMIGA_RESOURCE_DIRECTORY ATARI_RESOURCE_DIRECTORY [SOURCE_DIRECTORY] & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
set "SRC=%PORT%\present"
if not "%~4"=="" set "SRC=%~f4"
"python.exe" "%PORT%\tests\native-audit\prepare-specialized-placement.py" "%OUT%\sources" "%SRC%" || exit /b 2
set "INCS=/I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen""
set "FLAGS=/nologo /std:c17 /W4 /WX /wd4505 /Gy /Gw /D_CRT_SECURE_NO_WARNINGS /DCIV_OBSERVER=1"
set "FAILED=0"
for %%N in (amiga atari) do (
    set "DEFS="
    set "DATA=%~f2"
    if "%%N"=="atari" (set "DEFS=/DTEST_ATARI /FI"%PORT%\present\patari_namespace.h"" & set "DATA=%~f3")
    set "KIND=0"
    for %%S in (dialog production diplomacy ending aerial) do (
        set /a KIND+=1
        mkdir "%OUT%\%%N-%%S"
        pushd "%OUT%\%%N-%%S"
        set "SOURCE=%OUT:\=/%/sources/%%S.inc"
        cl %FLAGS% !DEFS! /DSPECIAL_KIND=!KIND! /DSPECIAL_SOURCE=\"!SOURCE!\" %INCS% "%PORT%\tests\native-audit\specialized-placement.c" "%PORT%\present\p%%N_assets.c" "%PORT%\res\amiga_hunk.c" "%PORT%\res\amiga_resource.c" "%PORT%\res\atari_resource.c" "%PORT%\present\p%%N_place.c" "%PORT%\present\p%%N_draw.c" "%PORT%\present\p%%N_ui.c" "%PORT%\present\frame.c" "%PORT%\present\scale.c" "%PORT%\present\dos\pdos_charmap.c" /Fe:specialized-placement.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
        if errorlevel 1 goto compile_failed
        .\specialized-placement.exe "!DATA!" > results.txt
        if errorlevel 1 set "FAILED=1"
        type results.txt
        popd
    )
)
exit /b %FAILED%
:compile_failed
type compile.log
popd
exit /b 1
