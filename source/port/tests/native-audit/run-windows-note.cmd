@echo off
setlocal
if "%~3"=="" (echo Usage: run-windows-note.cmd NEW_OUTPUT GAMEDATA PRODUCT_PORTABLE_RSP & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
set "DATA=%~f2"
set "RSP=%~f3"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
python.exe "%PORT%\tests\native-audit\prepare-note-link.py" "%RSP%" "%OUT%\portable.rsp" || exit /b 2
set "INCS=/I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen" /I"%PORT%\tests\headless""
pushd "%OUT%"
cl /nologo /c /std:c17 /MT /O2 /Gy /Gw /W4 /WX /D_CRT_SECURE_NO_WARNINGS %INCS% "%PORT%\tests\native-audit\windows-note-reflow.c" "%PORT%\tests\headless\host_headless.c" > compile.log 2>&1
if errorlevel 1 (type compile.log & popd & exit /b 2)
link /nologo /STACK:16777216 windows-note-reflow.obj host_headless.obj @portable.rsp /OUT:windows-note.exe /OPT:REF > link.log 2>&1
if errorlevel 1 (type link.log & popd & exit /b 2)
.\windows-note.exe "%DATA%\civ.exe" "%DATA%" > results.txt 2>&1
set "RESULT=%errorlevel%"
type results.txt
popd
exit /b %RESULT%
