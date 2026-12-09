@echo off
rem Builds RenNode Studio (native), builds the native Win32 Uninstall.exe and
rem RenNodeStudio-Setup-1.1.0.exe (zero external installer tools required),
rem and Authenticode-signs all binaries when a certificate is configured.
rem
rem Code signing environment variables (optional):
rem   SIGN_CERT_PFX      Path to .pfx/.p12 code-signing certificate
rem                      (auto-uses installer\certs\RenNodeStudio-Local.pfx if present)
rem   SIGN_CERT_PASS     Password for the certificate
rem   SIGN_TIMESTAMP_URL RFC3161 timestamp server (default: http://timestamp.digicert.com)
setlocal
cd /d "%~dp0\.."

if "%SIGN_CERT_PFX%"=="" (
  if exist "installer\certs\RenNodeStudio-Local.pfx" (
    set "SIGN_CERT_PFX=installer\certs\RenNodeStudio-Local.pfx"
    if "%SIGN_CERT_PASS%"=="" set "SIGN_CERT_PASS=RenNodeLocalSign!2026"
  )
)

echo [1/5] Building RenNodeStudio.exe...
if /i not "%1"=="--skip-app-build" (
  call build.bat
  if errorlevel 1 exit /b 1
) else (
  if not exist build\RenNodeStudio.exe (
    call build.bat
    if errorlevel 1 exit /b 1
  )
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find VC\Auxiliary\Build\vcvars64.bat`) do set "VCVARS=%%i"
if not defined VCVARS (
  echo [installer] MSVC C++ build tools not found.
  exit /b 1
)
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1

if not exist dist mkdir dist
if not exist build\inst_stage mkdir build\inst_stage

echo [2/5] Building native Uninstall.exe...
rc /nologo /d RENNODE_UNINSTALLER_ONLY /fo build\uninstall.res installer\installer.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /utf-8 /EHsc /W4 /permissive- /O2 /DNDEBUG ^
  /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DRENNODE_UNINSTALLER_ONLY ^
  /Fobuild\ /Fdbuild\ /Febuild\Uninstall.exe installer\Installer.cpp src\Gfx.cpp src\Icons.cpp src\Zip.cpp src\Utf.cpp build\uninstall.res ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:installer\installer.manifest ^
  d2d1.lib dwrite.lib windowscodecs.lib dwmapi.lib user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib uuid.lib
if errorlevel 1 exit /b 1

call :sign_file "build\RenNodeStudio.exe"
if errorlevel 1 exit /b 1
call :sign_file "build\RenNodeInspector.exe"
if errorlevel 1 exit /b 1
call :sign_file "build\Uninstall.exe"
if errorlevel 1 exit /b 1

echo [3/5] Packaging compressed payload archive...
rmdir /s /q build\inst_stage 2>nul
mkdir build\inst_stage
mkdir build\inst_stage\locales
copy /y build\RenNodeStudio.exe build\inst_stage\ >nul
copy /y build\Uninstall.exe build\inst_stage\ >nul
copy /y build\THIRD_PARTY_LICENSES.txt build\inst_stage\ >nul
copy /y build\locales\*.json build\inst_stage\locales\ >nul
del /f /q build\installer_payload.zip 2>nul
powershell -NoProfile -ExecutionPolicy Bypass -Command "Add-Type -AssemblyName System.IO.Compression.FileSystem; [System.IO.Compression.ZipFile]::CreateFromDirectory((Resolve-Path 'build\inst_stage').Path, (Join-Path (Resolve-Path 'build').Path 'installer_payload.zip'), [System.IO.Compression.CompressionLevel]::Optimal, $false)"
if errorlevel 1 exit /b 1

echo [4/5] Building native RenNodeStudio-Setup-1.1.0.exe...
rc /nologo /d EMBED_PAYLOAD /fo build\installer.res installer\installer.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /utf-8 /EHsc /W4 /permissive- /O2 /DNDEBUG ^
  /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN ^
  /Fobuild\ /Fdbuild\ /Fedist\RenNodeStudio-Setup-1.1.0.exe installer\Installer.cpp src\Gfx.cpp src\Icons.cpp src\Zip.cpp src\Utf.cpp build\installer.res ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:installer\installer.manifest ^
  d2d1.lib dwrite.lib windowscodecs.lib dwmapi.lib user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib uuid.lib
if errorlevel 1 exit /b 1

echo [5/5] Signing installer...
call :sign_file "dist\RenNodeStudio-Setup-1.1.0.exe"
if errorlevel 1 exit /b 1

echo [done] dist\RenNodeStudio-Setup-1.1.0.exe
exit /b 0

:sign_file
set "TARGET=%~1"
if "%SIGN_CERT_PFX%"=="" (
  echo [sign] No certificate configured; skipping Authenticode signature for %TARGET%.
  exit /b 0
)
set "TS_URL=%SIGN_TIMESTAMP_URL%"
if "%TS_URL%"=="" set "TS_URL=http://timestamp.digicert.com"
set "SIGNTOOL="
for %%P in (signtool.exe) do if not "%%~$PATH:P"=="" set "SIGNTOOL=%%~$PATH:P"
if not defined SIGNTOOL (
  for /f "delims=" %%F in ('dir /b /s "%ProgramFiles(x86)%\Windows Kits\10\bin\*\x64\signtool.exe" 2^>nul') do set "SIGNTOOL=%%F"
)
if not defined SIGNTOOL (
  echo [sign] signtool.exe not found in Windows SDK; cannot sign %TARGET%.
  exit /b 1
)
echo [sign] Signing %TARGET%...
"%SIGNTOOL%" sign /fd SHA256 /tr "%TS_URL%" /td SHA256 /f "%SIGN_CERT_PFX%" /p "%SIGN_CERT_PASS%" "%TARGET%" >nul 2>&1
if not errorlevel 1 exit /b 0
echo [sign] Timestamp server unreachable; signing locally with SHA256...
"%SIGNTOOL%" sign /fd SHA256 /f "%SIGN_CERT_PFX%" /p "%SIGN_CERT_PASS%" "%TARGET%"
exit /b %errorlevel%
