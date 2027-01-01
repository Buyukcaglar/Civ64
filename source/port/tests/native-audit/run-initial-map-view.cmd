@echo off
setlocal
if "%~1"=="" (echo Usage: run-initial-map-view.cmd NEW_OUTPUT_DIRECTORY [PMAP_SOURCE] & exit /b 2)
for %%P in ("%~dp0..\..") do set "PORT=%%~fP"
set "OUT=%~f1"
if exist "%OUT%" (echo Refusing to overwrite an existing output directory. & exit /b 3)
call "%PORT%\..\..\scripts\Setup-Msvc.cmd" || exit /b 2
mkdir "%OUT%" || exit /b 2
set "SOURCE=%PORT:\=/%/present/map/pmap_inview.c"
if not "%~2"=="" set "SOURCE=%~f2"
set "SOURCE=%SOURCE:\=/%"
pushd "%OUT%"
cl /nologo /std:c17 /W4 /WX /O2 /Zc:inline /Gy /Gw /D_CRT_SECURE_NO_WARNINGS /DCIV_OBSERVER=1 /DPMAP_SOURCE=\"%SOURCE%\" /I"%PORT%\platform\w16" /I"%PORT%\present" /I"%PORT%\present\map" /I"%PORT%\res" /I"%PORT%\rt" /I"%PORT%\core" /I"%PORT%\core\gen" "%~dp0initial-map-view.c" "%PORT%\present\map\pmap_snap.c" "%PORT%\present\map\pmap_state.c" "%PORT%\present\frame.c" /Fe:initial-view.exe /link /INCREMENTAL:NO /OPT:REF > compile.log 2>&1
if errorlevel 1 (type compile.log & popd & exit /b 2)
.\initial-view.exe > results.txt
set "RESULT=%errorlevel%"
type results.txt
popd
exit /b %RESULT%
