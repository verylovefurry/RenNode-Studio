@echo off
setlocal
set "TOOL_EXE=%~dp0rennode-native\build\RenNodeInspector.exe"
if exist "%TOOL_EXE%" goto :launch
echo Building RenNode Forensic Inspector...
call "%~dp0rennode-native\build.bat"
if errorlevel 1 (
  echo Build failed.
  pause
  exit /b 1
)
:launch
if "%~1"=="" (
  start "" "%TOOL_EXE%"
  exit /b 0
)
start "" "%TOOL_EXE%" "%~1"
exit /b 0
