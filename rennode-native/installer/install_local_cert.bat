@echo off
rem Installs RenNodeStudio-Local.cer into CurrentUser Trusted Root and Trusted Publishers
rem so Windows recognizes the local Authenticode signature as trusted on this PC.
setlocal
set "CER=%~dp0certs\RenNodeStudio-Local.cer"
if not exist "%CER%" (
  echo Certificate not found: %CER%
  echo Run installer\sign_local_cert.ps1 first.
  pause
  exit /b 1
)
echo Installing RenNode Studio local code-signing certificate into Windows trust stores...
echo (Windows may ask you to confirm adding the certificate to Trusted Root.)
powershell -NoProfile -ExecutionPolicy Bypass -Command "Import-Certificate -FilePath '%CER%' -CertStoreLocation 'Cert:\CurrentUser\Root' | Out-Null; Import-Certificate -FilePath '%CER%' -CertStoreLocation 'Cert:\CurrentUser\TrustedPublisher' | Out-Null; Write-Host 'Certificate trust installed successfully.'"
if errorlevel 1 (
  echo Installation cancelled or failed.
  pause
  exit /b 1
)
pause
exit /b 0
