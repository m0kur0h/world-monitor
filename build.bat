@echo off
rem Usage: build.bat        (app)      build.bat test   (app + unit tests)
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" echo Visual Studio 2022 with "Desktop development with C++" is required. & exit /b 1
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo C++ build tools were not found. & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1
if not exist build\obj mkdir build\obj
if not exist build\tobj mkdir build\tobj
set "FLAGS=/nologo /std:c++20 /utf-8 /EHsc /O2 /MT /W3 /MP /DUNICODE /D_UNICODE"
rc /nologo /c65001 /fo build\obj\lang.res src\lang.rc
if errorlevel 1 exit /b 1
cl %FLAGS% /Fo:build\obj\ src\*.cpp /Fe:build\obj\WorldMonitor.exe /link build\obj\lang.res /SUBSYSTEM:WINDOWS
if errorlevel 1 exit /b 1
if /i "%~1"=="test" (
  cl %FLAGS% /Fo:build\tobj\ tests\tests.cpp /Fe:build\tests.exe /link build\obj\common.obj build\obj\net.obj build\obj\orbit.obj build\obj\solar.obj build\obj\satmodel.obj build\obj\feeds.obj build\obj\feeds_more.obj build\obj\i18n.obj build\obj\media.obj build\obj\tiles.obj user32.lib oleaut32.lib
  if errorlevel 1 exit /b 1
  build\tests.exe
  if errorlevel 1 exit /b 1
)
if /i "%~2"=="nodeploy" echo OK: build\obj\WorldMonitor.exe & exit /b 0
rem A running exe can be renamed but not overwritten, so move it aside first.
del /q build\WorldMonitor.old*.exe >nul 2>nul
if exist build\WorldMonitor.exe ren build\WorldMonitor.exe WorldMonitor.old%RANDOM%.exe
copy /y build\obj\WorldMonitor.exe build\WorldMonitor.exe >nul
if errorlevel 1 exit /b 1
echo OK: build\WorldMonitor.exe
