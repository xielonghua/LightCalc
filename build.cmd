@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
set "flags=/nologo /utf-8 /std:c++17 /EHsc /W4 /WX /O1 /MT /GL /Fo:build\"
if "%1"=="test" (
 cl %flags% tests.cpp /Fe:build\tests.exe /link /LTCG || exit /b 1
 build\tests.exe || exit /b 1
 exit /b 0
)
if "%1"=="bench" (
 cl %flags% bench.cpp user32.lib psapi.lib /Fe:build\bench.exe /link /LTCG /SUBSYSTEM:CONSOLE || exit /b 1
 build\bench.exe || exit /b 1
 exit /b 0
)
set /p VERSION=<version.txt
>build\version.h echo #define VERSION_TEXT L"%VERSION%"
>>build\version.h echo #define VERSION_NUM %VERSION:.=,%,0
rc /nologo /c65001 /fo build\app.res app.rc || exit /b 1
if "%1"=="pages" goto smoke
if "%1"=="smoke" goto smoke
goto app
:smoke
cl %flags% smoke.cpp build\app.res user32.lib gdi32.lib advapi32.lib /Fe:build\smoke.exe /link /LTCG /SUBSYSTEM:CONSOLE || exit /b 1
build\smoke.exe pages || exit /b 1
if "%1"=="pages" exit /b 0
build\smoke.exe || exit /b 1
exit /b 0
:app
set "output=LightCalc.exe"
if "%1"=="stage" set "output=build\LightCalc.exe"
cl %flags% main.cpp build\app.res user32.lib gdi32.lib advapi32.lib /Fe:%output% /link /LTCG /SUBSYSTEM:WINDOWS,6.01 /OPT:REF /OPT:ICF || exit /b 1
dumpbin /imports %output% >build\imports.txt
dumpbin /headers %output% >build\headers.txt
