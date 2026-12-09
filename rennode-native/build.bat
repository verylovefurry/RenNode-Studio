@echo off
rem Builds RenNode Studio (native) with MSVC. Usage: build.bat [debug]
setlocal
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find VC\Auxiliary\Build\vcvars64.bat`) do set "VCVARS=%%i"
if not defined VCVARS (
  echo [build] MSVC C++ build tools not found.
  exit /b 1
)
rem vcvars looks for vswhere on PATH.
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VCVARS%" >nul || exit /b 1

if not exist build mkdir build
set "OPT=/O2 /DNDEBUG"
if /i "%1"=="debug" set "OPT=/Od /Zi /DDEBUG"

cl /nologo /std:c++20 /utf-8 /EHsc /W4 /permissive- %OPT% ^
  /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN ^
  /Fobuild\ /Fdbuild\ /Febuild\RenNodeStudio.exe src\*.cpp ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:src\app.manifest ^
  d2d1.lib dwrite.lib windowscodecs.lib dwmapi.lib user32.lib gdi32.lib shell32.lib ole32.lib uxtheme.lib advapi32.lib psapi.lib comdlg32.lib winhttp.lib bcrypt.lib crypt32.lib mfplat.lib mfreadwrite.lib mfuuid.lib winmm.lib
if errorlevel 1 exit /b 1

rem UI language tables and third-party license notice.
if not exist build\locales mkdir build\locales
copy /y locales\*.json build\locales\ >nul
copy /y THIRD_PARTY_LICENSES.txt build\THIRD_PARTY_LICENSES.txt >nul

rem Standalone forensic watermark analyzer tool (GUI + --cli).
cl /nologo /std:c++20 /utf-8 /EHsc /W4 /permissive- %OPT% ^
  /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN ^
  /Fobuild\ /Fdbuild\ /Febuild\RenNodeInspector.exe tools\RenNodeInspector.cpp src\Watermark.cpp src\Gfx.cpp src\Icons.cpp src\Zip.cpp src\Json.cpp src\Utf.cpp ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:src\app.manifest ^
  d2d1.lib dwrite.lib windowscodecs.lib dwmapi.lib user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib bcrypt.lib uuid.lib
if errorlevel 1 exit /b 1

echo [build] build\RenNodeStudio.exe
echo [build] build\RenNodeInspector.exe
