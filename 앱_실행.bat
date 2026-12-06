@echo off
setlocal
set "APP_EXE=%~dp0rennode-native\build\RenNodeStudio.exe"
if exist "%APP_EXE%" goto :launch
echo Building RenNode Studio...
call "%~dp0rennode-native\build.bat"
if errorlevel 1 (
  echo Build failed.
  pause
  exit /b 1
)
:launch
if not exist "%APP_EXE%" (
  echo RenNodeStudio.exe not found: %APP_EXE%
  pause
  exit /b 1
)
start "" "%APP_EXE%"
exit /b 0
