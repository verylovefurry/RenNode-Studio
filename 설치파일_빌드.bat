@echo off
setlocal
echo Building RenNode Studio Native Windows Installer...
call "%~dp0rennode-native\installer\build_installer.bat"
if errorlevel 1 (
  echo Installer build failed.
  pause
  exit /b 1
)
echo Done! Setup executable: %~dp0rennode-native\dist\RenNodeStudio-Setup-1.0.0.exe
pause
exit /b 0
