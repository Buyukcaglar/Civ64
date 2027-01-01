@echo off
rem This script intentionally has no SETLOCAL: callers inherit the toolchain.
rem Reuse only an x64 Visual Studio environment with an available compiler.
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    where cl.exe >nul 2>nul
    if not errorlevel 1 exit /b 0
)

set "PATH=%SystemRoot%\System32;%PATH%"
set "CIV_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "CIV_VS_INSTALL="
if defined CIV_VCVARS64 (
    if not exist "%CIV_VCVARS64%" (
        echo CIV_TOOLCHAIN_ERROR=CIV_VCVARS64 does not name an existing vcvars64.bat.
        exit /b 1
    )
    call "%CIV_VCVARS64%" >nul
    if errorlevel 1 exit /b 1
    goto verify
)
if exist "%CIV_VSWHERE%" (
    for /f "usebackq tokens=*" %%I in (`"%CIV_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "CIV_VS_INSTALL=%%I"
)
if not defined CIV_VS_INSTALL (
    echo CIV_TOOLCHAIN_ERROR=MSVC x64 tools were not found. Install Visual Studio C++ Build Tools or set CIV_VCVARS64 to vcvars64.bat.
    exit /b 1
)
call "%CIV_VS_INSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
:verify
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo CIV_TOOLCHAIN_ERROR=The selected toolchain does not target x64.
    exit /b 1
)
where cl.exe >nul 2>nul
if errorlevel 1 (
    echo CIV_TOOLCHAIN_ERROR=cl.exe is unavailable after toolchain setup.
    exit /b 1
)
exit /b 0
