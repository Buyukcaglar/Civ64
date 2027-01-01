@echo off
setlocal EnableDelayedExpansion
if "%~1"=="" (echo Usage: run.cmd NEW_OUTPUT_DIRECTORY & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
set "TEMPLATE="
if not "%~2"=="" (
    "python.exe" "%PORT%\tests\native-audit\prepare-note-template.py" "%~f2" "%OUT%\note-template.inc" || exit /b 2
    set "HEADER=%OUT:\=/%/note-template.inc"
    set "TEMPLATE=/DNOTE_TEMPLATE_HEADER=\"!HEADER!\""
)
set "INCS=/I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen""
set "FLAGS=/nologo /std:c17 /W4 /WX /Gy /Gw /D_CRT_SECURE_NO_WARNINGS /DCIV_OBSERVER=1"
set "MODAL=%PORT:\=/%/present/pamiga_modal.c"
for %%N in (amiga atari) do (
    mkdir "%OUT%\%%N"
    pushd "%OUT%\%%N"
    set "DEFS="
    if "%%N"=="atari" set "DEFS=/DTEST_ATARI /FI"%PORT%\present\patari_namespace.h""
    cl %FLAGS% !DEFS! /DMODAL_SOURCE=\"%MODAL%\" %INCS% "%PORT%\tests\native-audit\text.c" "%PORT%\present\p%%N_draw.c" "%PORT%\present\p%%N_place.c" "%PORT%\present\p%%N_ui.c" "%PORT%\present\p%%N_fx.c" "%PORT%\present\frame.c" "%PORT%\present\scale.c" "%PORT%\present\dos\pdos_charmap.c" /Fe:text.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
    if errorlevel 1 (type compile.log & popd & exit /b 1)
    .\text.exe > results.txt
    if errorlevel 1 (type results.txt & popd & exit /b 1)
    type results.txt
    set "DEFS=!DEFS! !TEMPLATE!"
    cl %FLAGS% !DEFS! /DMODAL_SOURCE=\"%MODAL%\" %INCS% "%PORT%\tests\native-audit\hidden-note.c" "%PORT%\present\p%%N_draw.c" "%PORT%\present\p%%N_place.c" "%PORT%\present\p%%N_ui.c" "%PORT%\present\p%%N_fx.c" "%PORT%\present\frame.c" "%PORT%\present\scale.c" "%PORT%\present\dos\pdos_charmap.c" /Fe:hidden-note.exe /link /INCREMENTAL:NO /OPT:REF > compile-hidden-note.log 2>&1
    if errorlevel 1 (type compile-hidden-note.log & popd & exit /b 1)
    .\hidden-note.exe > results-hidden-note.txt
    if errorlevel 1 (type results-hidden-note.txt & popd & exit /b 1)
    type results-hidden-note.txt
    popd
)
mkdir "%OUT%\clock"
"python.exe" "%PORT%\tests\native-audit\prepare-policy.py" "%OUT%\clock\policy.c" || exit /b 2
pushd "%OUT%\clock"
cl %FLAGS% %INCS% "%PORT%\tests\native-audit\clock.c" policy.c "%PORT%\present\pamiga_clock.c" "%PORT%\present\patari_clock.c" /Fe:clock.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
if errorlevel 1 (type compile.log & popd & exit /b 1)
.\clock.exe > results.txt
set "RESULT=%errorlevel%"
type results.txt
popd
exit /b %RESULT%
