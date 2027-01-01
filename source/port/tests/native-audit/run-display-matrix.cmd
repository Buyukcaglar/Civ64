@echo off
setlocal
if "%~1"=="" (echo Usage: run-display-matrix.cmd NEW_OUTPUT_DIRECTORY [PRESENT_SOURCE] & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
"python.exe" "%~dp0prepare-display-matrix.py" "%OUT%\layout.c" %2 || exit /b 2
pushd "%OUT%"
cl /nologo /std:c17 /W4 /WX /Gy /Gw /D_CRT_SECURE_NO_WARNINGS /DCIV_OBSERVER=1 /I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen" "%~dp0display-matrix.c" layout.c "%PORT%\present\scale.c" "%PORT%\present\crt.c" "%PORT%\present\frame.c" /Fe:display-matrix.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
if errorlevel 1 (type compile.log & popd & exit /b 2)
.\display-matrix.exe > results.txt
set "RESULT=%errorlevel%"
type results.txt
popd
exit /b %RESULT%
