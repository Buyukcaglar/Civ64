@echo off
setlocal EnableDelayedExpansion
if "%~1"=="" (echo Usage: run-modal-placement.cmd NEW_OUTPUT_DIRECTORY [MODAL_SOURCE] & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
set "INCS=/I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen""
set "FLAGS=/nologo /std:c17 /W4 /WX /Gy /Gw /D_CRT_SECURE_NO_WARNINGS /DCIV_OBSERVER=1"
set "MODAL=%PORT:\=/%/present/pamiga_modal.c"
if not "%~2"=="" set "MODAL=%~f2"
set "MODAL=%MODAL:\=/%"
set "FAILED=0"
for %%N in (amiga atari) do (
    mkdir "%OUT%\%%N"
    pushd "%OUT%\%%N"
    set "DEFS="
    if "%%N"=="atari" set "DEFS=/DTEST_ATARI /FI"%PORT%\present\patari_namespace.h""
    cl %FLAGS% !DEFS! /DMODAL_SOURCE=\"%MODAL%\" %INCS% "%PORT%\tests\native-audit\modal-placement.c" "%PORT%\present\p%%N_place.c" "%PORT%\present\p%%N_draw.c" "%PORT%\present\p%%N_ui.c" "%PORT%\present\p%%N_fx.c" "%PORT%\present\frame.c" "%PORT%\present\scale.c" "%PORT%\present\dos\pdos_charmap.c" /Fe:modal-placement.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
    if errorlevel 1 (type compile.log & popd & exit /b 1)
    .\modal-placement.exe > results.txt
    if errorlevel 1 set "FAILED=1"
    type results.txt
    popd
)
exit /b %FAILED%
