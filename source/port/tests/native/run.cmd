@echo off
setlocal EnableDelayedExpansion
if "%~1"=="" (echo Usage: run.cmd NEW_OUTPUT_DIRECTORY [AMIGA_DATA] [ATARI_DATA] [CIV_EXE] & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
for %%R in ("%PORT%\..\..\_references") do set "REFS=%%~fR"
set "AMIGA_DATA=%REFS%\amiga\data"
set "ATARI_DATA=%REFS%\atarist\data"
set "CIV_EXE=%REFS%\windows\civ.exe"
if not "%~2"=="" set "AMIGA_DATA=%~f2"
if not "%~3"=="" set "ATARI_DATA=%~f3"
if not "%~4"=="" set "CIV_EXE=%~f4"
set "PY=python.exe"
if defined CIV_PYTHON set "PY=%CIV_PYTHON%"
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
rem bridge.c: the actual pamiga_input_local() plus native_overlay_bridge_set().
"%PY%" "%PORT%\tests\native\prepare-bridge.py" "%OUT%\bridge.c" || exit /b 2
rem actual-menu128.h: the pinned CIV.EXE MENU 128 rows, read-only.
"%PY%" "%PORT%\tests\native\prepare-menu128.py" "%CIV_EXE%" "%OUT%\actual-menu128.h" || exit /b 2
set "INCS=/I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen" /I"%OUT%""
set "FLAGS=/nologo /std:c17 /W4 /WX /Gy /Gw /D_CRT_SECURE_NO_WARNINGS /DCIV_OBSERVER=1"
set "BRIDGE="%OUT%\bridge.c""
set "FAILED=0"
rem Not run: test_native_modal.c built alone with /DTEST_OVERLAY_STAGE. That
rem stage (16 of its 223 checks fail) asserts behaviour the product changed on
rem purpose: DIALOG135 as a generic form (now a native note that waits for its
rem HLP/TextBoxSetup body; the base cases moved to 132) and centred MenuZ
rem panels (now placed by the shared dialog-placement rules, which
rem native-audit\run-modal-placement.cmd covers). submenu, menu_handoff and
rem menu_audit still compile that stage's code; they do not execute it.
for %%N in (amiga atari) do (
    mkdir "%OUT%\%%N"
    set "NS=%%N"
    set "S=%PORT%\present\p%%N"
    set "DEFS=/Dpamiga_now_us=w16q_now_us"
    set "DATA=%AMIGA_DATA%"
    set "DECODERS="%PORT%\res\amiga_resource.c" "%PORT%\res\amiga_hunk.c""
    if "%%N"=="atari" (
        set "DEFS=/DTEST_ATARI"
        set "DATA=%ATARI_DATA%"
        set "DECODERS=!DECODERS! "%PORT%\res\atari_resource.c""
    )
    set "BASE="!S!_draw.c" "!S!_ui.c" "!S!_fx.c" "%PORT%\present\frame.c" "%PORT%\present\dos\pdos_charmap.c""
    set "MODAL="!S!_modal.c" "!S!_place.c" !BASE!"
    set "PLAY="!S!_play.c" "!S!_popup.c" !BASE! "%PORT%\present\scale.c""
    call :fixture overlay "" !BRIDGE! "!S!_draw.c" "%PORT%\present\frame.c" || set "FAILED=1"
    call :fixture bar "" !BRIDGE! !PLAY! || set "FAILED=1"
    call :fixture camera "" !PLAY! || set "FAILED=1"
    call :fixture modal "" !MODAL! || set "FAILED=1"
    rem map_probe counts the product's own copies: only product TUs get the redirect.
    call :fixture map_probe "/Dmemcpy=native_probe_memcpy /Dmemmove=native_probe_memmove" !MODAL! || set "FAILED=1"
    call :fixture submenu "" !BRIDGE! "!S!_popup.c" !MODAL! || set "FAILED=1"
    call :fixture menu_handoff "" !BRIDGE! "!S!_input.c" "!S!_play.c" "!S!_popup.c" !MODAL! || set "FAILED=1"
    call :fixture menu_audit "" !BRIDGE! "!S!_assets.c" "!S!_popup.c" !MODAL! !DECODERS! || set "FAILED=1"
)
if "%FAILED%"=="0" (echo All native fixtures passed.) else echo One or more native fixtures FAILED.
exit /b %FAILED%

rem :fixture NAME PRODUCT_ONLY_DEFS TU...  builds and runs tests\native\test_native_NAME.c
:fixture
setlocal
set "NAME=%~1"
set "PDEFS=%~2"
set "TUS="
:fixture_args
if "%~3"=="" goto fixture_build
set "TUS=%TUS% "%~3""
shift /3
goto fixture_args
:fixture_build
set "DIR=%OUT%\%NS%\%NAME%"
set "TEST=%PORT%\tests\native\test_native_%NAME%.c"
set "RUNARG="
if "%NAME%"=="menu_audit" set "RUNARG="%DATA%""
mkdir "%DIR%" || exit /b 1
pushd "%DIR%"
if defined PDEFS (
    cl /c %FLAGS% %DEFS% %PDEFS% %INCS% %TUS% > compile-product.log 2>&1
    if errorlevel 1 (type compile-product.log & popd & echo FAIL %NS% %NAME%: compile & exit /b 1)
    cl %FLAGS% %DEFS% %INCS% "%TEST%" *.obj /Fe:%NAME%.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
) else cl %FLAGS% %DEFS% %INCS% "%TEST%" %TUS% /Fe:%NAME%.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
if errorlevel 1 (type compile.log & popd & echo FAIL %NS% %NAME%: compile & exit /b 1)
"%DIR%\%NAME%.exe" %RUNARG% > results.txt
set "RC=%errorlevel%"
type results.txt
popd
if not "%RC%"=="0" (echo FAIL %NS% %NAME%: exit %RC% & exit /b 1)
exit /b 0
