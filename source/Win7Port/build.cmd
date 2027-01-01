@echo off
rem Win7Port\build.cmd - Civ64-Win7.exe, civ64 for Windows 7 SP1 x64 (Win7Port\README.md).  Run by full path:
rem     cmd /c <civ64>\source\Win7Port\build.cmd
rem Builds claude\port's own sources, unchanged, into Win7Port\build: the portable layers (core, rt,
rem platform\w16, present, res) as the port's Release build compiles them (/std:c17), libmt32emu (C++14, into
rem mt32emu.lib; OPT-AUDIO-MT32-03), and the Win32
rem back end (with win7_compat.h force-included, /FI) and civ64's win64 sources, linked with
rem win64\civ64-win7.manifest.  Then the import check (tools\check_imports.py: every import on
rem tools\win7-imports.txt) and the Win32-headless tests (w32_test_*.exe, over the Win7 back end).
rem Toolchain: MSVC 14.44, the VS 2022 toolset, the last one that supports Windows 7 targets, as installed in VS 2026
rem (VS 2026's MSVC 14.5x does not); CIV_W7_VCVARS64 names another vcvars64.bat of that line.
rem It does not run claude\port's generation steps: build the port first (port\build.cmd) after
rem its sources change, so its generated files (dispatch table, stubs, DOS registry) are current.
setlocal EnableDelayedExpansion
set "W7=%~dp0"
set "W7=%W7:~0,-1%"
for %%i in ("%W7%\..\port") do set "PORT=%%~fi"
rem the first python.exe on the caller's PATH, found here: PATH is replaced below
set "PY="
for /f "delims=" %%p in ('where python.exe 2^>nul') do if not defined PY set "PY=%%p"
if not defined PY (
    echo BUILD_ERROR=python.exe is not on PATH
    exit /b 2
)

rem ---- toolchain: a fresh x64 environment of the VS 2022 toolset, whatever the caller's -------------
set "VCVER="
if not defined CIV_W7_VCVARS64 (
    set "CIV_W7_VCVARS64=C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Auxiliary\Build\vcvars64.bat"
    set "VCVER=-vcvars_ver=14.44"
)
if not exist "%CIV_W7_VCVARS64%" (
    echo BUILD_ERROR=no vcvars64.bat at "%CIV_W7_VCVARS64%": install the MSVC 14.44 toolset ^(VS 2022 or later^) or set CIV_W7_VCVARS64
    exit /b 2
)
set "PATH=%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\Wbem;%SystemRoot%\System32\WindowsPowerShell\v1.0"
for %%v in (INCLUDE LIB LIBPATH VCINSTALLDIR VCToolsVersion VCToolsInstallDir VSINSTALLDIR VisualStudioVersion VSCMD_ARG_TGT_ARCH VSCMD_ARG_HOST_ARCH VSCMD_VER __VSCMD_PREINIT_PATH __DOTNET_PREFERRED_BITNESS) do set "%%v="
call "%CIV_W7_VCVARS64%" %VCVER% >nul
if errorlevel 1 (
    echo BUILD_ERROR=vcvars64.bat failed
    exit /b 2
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo BUILD_ERROR=the toolchain does not target x64
    exit /b 2
)
if not "%VCToolsVersion:~0,4%"=="14.4" (
    echo BUILD_ERROR=MSVC %VCToolsVersion% is not 14.4x: Windows 7 needs the VS 2022 toolset
    exit /b 2
)
echo toolchain: MSVC %VCToolsVersion%, Windows SDK %WindowsSDKVersion%

set "B=%W7%\build"
set "OUT=%B%\x64\Release"
set "EXE=Civ64-Win7.exe"
set "OBJ=%B%\obj\Release"
rem /wd4127: MSVC 14.4x (VS 2022) warns on comparisons of constants that 14.5x accepts
set "CFLAGS=/nologo /c /W4 /WX /permissive- /fp:precise /MT /O2 /Zi /wd4702 /wd4127 /D_CRT_SECURE_NO_WARNINGS"
set "LFLAGS=/nologo /DEBUG /WX"
rem third_party\mt32emu-config: libmt32emu's config.h, which its header mt32emu.h reads (res\mt32_synth.c)
set "INCS=/I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen" /I"%PORT%\third_party\mt32emu-config""
rem libmt32emu 2.8.3 (OPT-AUDIO-MT32-03; port\third_party\README.md): its C++ sources, unchanged, as the port's
rem build.cmd compiles them, into mt32emu.lib, which the portable response file names
set "MT32DIR=%PORT%\third_party\mt32emu\src"
set "MT32SRC="%MT32DIR%\Analog.cpp" "%MT32DIR%\BReverbModel.cpp" "%MT32DIR%\Display.cpp" "%MT32DIR%\File.cpp" "%MT32DIR%\FileStream.cpp" "%MT32DIR%\LA32FloatWaveGenerator.cpp" "%MT32DIR%\LA32Ramp.cpp" "%MT32DIR%\LA32WaveGenerator.cpp" "%MT32DIR%\MidiStreamParser.cpp" "%MT32DIR%\Part.cpp" "%MT32DIR%\Partial.cpp" "%MT32DIR%\PartialManager.cpp" "%MT32DIR%\Poly.cpp" "%MT32DIR%\ROMInfo.cpp" "%MT32DIR%\Synth.cpp" "%MT32DIR%\Tables.cpp" "%MT32DIR%\TVA.cpp" "%MT32DIR%\TVF.cpp" "%MT32DIR%\TVP.cpp" "%MT32DIR%\sha1\sha1.cpp" "%MT32DIR%\SampleRateConverter.cpp" "%MT32DIR%\c_interface\c_interface.cpp" "%MT32DIR%\srchelper\srctools\src\FIRResampler.cpp" "%MT32DIR%\srchelper\srctools\src\SincResampler.cpp" "%MT32DIR%\srchelper\srctools\src\IIR2xResampler.cpp" "%MT32DIR%\srchelper\srctools\src\LinearResampler.cpp" "%MT32DIR%\srchelper\srctools\src\ResamplerModel.cpp" "%MT32DIR%\srchelper\InternalResampler.cpp""
set "CXXFLAGS=/nologo /c /W3 /WX /EHsc /permissive- /fp:precise /MT /O2 /Zi /std:c++14 /D_CRT_SECURE_NO_WARNINGS /D_CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES=1 /DMT32EMU_WITH_INTERNAL_RESAMPLER /DMT32EMU_WITH_STD_SNPRINTF"
set "CXXINCS=/I"%PORT%\third_party\mt32emu-config""
set "MT32LIB=%OBJ%\mt32emu.lib"
set "W7FI=/FI"%W7%\win7_compat.h""
for %%d in ("%OUT%" "%OBJ%\c17" "%OBJ%\win32" "%OBJ%\mt32emu") do if not exist "%%~d" mkdir "%%~d"
if exist "%OUT%\%EXE%" del /q "%OUT%\%EXE%"
if exist "%OUT%\w32_*.exe" del /q "%OUT%\w32_*.exe"

rem ---- the portable layers: claude\port's sources, as its Release build compiles them -------------
set /a NFILES=0
set "RSP=%B%\portable-Release.rsp"
if exist "%RSP%" del /q "%RSP%"
for %%f in ("%PORT%\platform\w16\*.c" "%PORT%\present\*.c" "%PORT%\present\dos\*.c" "%PORT%\present\dosx\*.c" "%PORT%\present\map\*.c" "%PORT%\present\bs\*.c" "%PORT%\present\modern\*.c" "%PORT%\res\*.c" "%PORT%\rt\*.c" "%PORT%\core\*.c" "%PORT%\core\gen\*.c") do (
    if exist "%%~f" (
        set /a NFILES+=1
        cl %CFLAGS% /std:c17 %INCS% /Fo"%OBJ%\c17\%%~nf.obj" /Fd"%OBJ%\c17\vc.pdb" "%%~f" >"%B%\cl-c17.log" 2>&1
        if errorlevel 1 (
            type "%B%\cl-c17.log"
            echo BUILD_ERROR=/std:c17 failed for %%~f
            exit /b 1
        )
        >>"%RSP%" echo "%OBJ%\c17\%%~nf.obj"
    )
)
echo portable sources compiled: !NFILES!
if exist "%OBJ%\mt32emu\*.obj" del /q "%OBJ%\mt32emu\*.obj"
if exist "%MT32LIB%" del /q "%MT32LIB%"
for %%f in (%MT32SRC%) do (
    cl %CXXFLAGS% %CXXINCS% /Fo"%OBJ%\mt32emu\%%~nf.obj" /Fd"%OBJ%\mt32emu\vc.pdb" "%%~f" >"%B%\cl-mt32emu.log" 2>&1
    if errorlevel 1 (
        type "%B%\cl-mt32emu.log"
        echo BUILD_ERROR=libmt32emu source %%~nxf failed to compile
        exit /b 1
    )
)
lib /nologo /OUT:"%MT32LIB%" "%OBJ%\mt32emu\*.obj" >"%B%\lib-mt32emu.log" 2>&1
if errorlevel 1 (
    type "%B%\lib-mt32emu.log"
    echo BUILD_ERROR=lib failed for mt32emu.lib
    exit /b 1
)
>>"%RSP%" echo "%MT32LIB%"
echo libmt32emu compiled into mt32emu.lib

rem ---- the Win32 back end and civ64's sources, with win7_compat.h ------------------------------
set "W32LIBS=user32.lib gdi32.lib winmm.lib shell32.lib ole32.lib uuid.lib advapi32.lib dwmapi.lib uxtheme.lib version.lib comdlg32.lib"
rem win7_compat.h goes only to the sources that call the functions it redirects (host_win32.c, and
rem test_host_win32.c below): civ64_game.c and the core's headers declare WinMain their own way
for %%w in ("%PORT%\platform\win32\host_win32.c" "%PORT%\win64\civ64_main.c" "%PORT%\win64\civ64_game.c" "%PORT%\win64\civ64_start.c" "%PORT%\win64\civ64_cfg.c" "%PORT%\win64\civ64_locate.c") do (
    set "FI="
    if /i "%%~nw"=="host_win32" set "FI=%W7FI%"
    cl %CFLAGS% /std:c17 !FI! %INCS% /Fo"%OBJ%\win32\%%~nw.obj" /Fd"%OBJ%\win32\vc.pdb" "%%~w" >"%B%\cl-win32.log" 2>&1
    if errorlevel 1 (
        type "%B%\cl-win32.log"
        echo BUILD_ERROR=win32 source %%~nw failed to compile
        exit /b 1
    )
)
rem the resources: the port's civ64.rc (icon, menu background, the current version) with
rem Civ64-Win7.exe's own names (tools\make_rc.py)
"%PY%" -I -B "%W7%\tools\make_rc.py" "%PORT%\win64\civ64.rc" "%B%\civ64-win7.rc" || exit /b 1
rc /nologo /i "%PORT%\win64" /fo "%OBJ%\win32\civ64-win7.res" "%B%\civ64-win7.rc" >"%B%\rc-civ64.log" 2>&1
if errorlevel 1 (
    type "%B%\rc-civ64.log"
    echo BUILD_ERROR=rc failed for civ64-win7.rc
    exit /b 1
)
link %LFLAGS% /STACK:16777216 /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /MANIFEST:EMBED /MANIFESTINPUT:"%W7%\win64\civ64-win7.manifest" /OUT:"%OUT%\%EXE%" "%OBJ%\win32\civ64_main.obj" "%OBJ%\win32\civ64_game.obj" "%OBJ%\win32\civ64_start.obj" "%OBJ%\win32\civ64_cfg.obj" "%OBJ%\win32\civ64_locate.obj" "%OBJ%\win32\host_win32.obj" "%OBJ%\win32\civ64-win7.res" @"%RSP%" %W32LIBS% >"%B%\link-civ64.log" 2>&1
if errorlevel 1 (
    type "%B%\link-civ64.log"
    echo BUILD_ERROR=link failed for civ64
    exit /b 1
)
if not exist "%OUT%\%EXE%" (
    type "%B%\link-civ64.log"
    echo BUILD_ERROR=link produced no %EXE%
    exit /b 1
)

rem ---- the import check: nothing Windows 7 lacks ------------------------------------------------
dumpbin /nologo /imports "%OUT%\%EXE%" >"%B%\civ64-imports.txt" 2>&1
if errorlevel 1 (
    echo BUILD_ERROR=dumpbin failed
    exit /b 1
)
"%PY%" -I -B "%W7%\tools\check_imports.py" "%B%\civ64-imports.txt" "%W7%\tools\win7-imports.txt"
if errorlevel 1 (
    echo BUILD_ERROR=%EXE% imports a function Windows 7 may not have
    exit /b 1
)
dumpbin /nologo /headers "%OUT%\%EXE%" | findstr /c:"operating system version" /c:"subsystem version"

rem ---- the Win32-headless tests over the Win7 back end ------------------------------------------
for %%t in ("%PORT%\tests\win32\test_*.c") do (
    set "FI="
    if /i "%%~nt"=="test_host_win32" set "FI=%W7FI%"
    rem /wd4127: MSVC 14.4x warns on the tests' checks of constants (CHECK(CIV64_SI_WAIT_MS == 5000u ...));
    rem 14.5x does not.  The tests only; %EXE% keeps the port's flags.
    cl %CFLAGS% /wd4127 /std:c17 !FI! %INCS% /Fo"%OBJ%\win32\%%~nt.obj" /Fd"%OBJ%\win32\vc.pdb" "%%~t" >"%B%\cl-win32.log" 2>&1
    if errorlevel 1 (
        type "%B%\cl-win32.log"
        echo BUILD_ERROR=win32 test %%~nt failed to compile
        exit /b 1
    )
    link %LFLAGS% /STACK:16777216 /SUBSYSTEM:CONSOLE /OUT:"%OUT%\w32_%%~nt.exe" "%OBJ%\win32\%%~nt.obj" "%OBJ%\win32\civ64_start.obj" "%OBJ%\win32\civ64_cfg.obj" "%OBJ%\win32\civ64_locate.obj" "%OBJ%\win32\host_win32.obj" @"%RSP%" %W32LIBS% >"%B%\link.log" 2>&1
    if errorlevel 1 (
        type "%B%\link.log"
        echo BUILD_ERROR=link failed for win32 test %%~nt
        exit /b 1
    )
)
echo BUILD_OK variant=Win7-Release out="%OUT%"
exit /b 0
