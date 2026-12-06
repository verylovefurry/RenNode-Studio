# Creates (if needed) a local RSA-4096 SHA-256 Authenticode code-signing certificate
# for RenNode Studio, exports .pfx / .cer into installer\certs\, and installs the
# public .cer into CurrentUser\Root and CurrentUser\TrustedPublisher so Windows
# trusts the signature on this PC.
param(
  [string]$CertDir = (Join-Path $PSScriptRoot "certs"),
  [string]$Password = "RenNodeLocalSign!2026",
  [switch]$TrustLocal
)

$ErrorActionPreference = "Stop"
if (-not (Test-Path $CertDir)) { New-Item -ItemType Directory -Path $CertDir | Out-Null }

$pfxPath = Join-Path $CertDir "RenNodeStudio-Local.pfx"
$cerPath = Join-Path $CertDir "RenNodeStudio-Local.cer"
$secPass = ConvertTo-SecureString -String $Password -Force -AsPlainText

$cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert -ErrorAction SilentlyContinue |
  Where-Object { $_.Subject -eq "CN=RenNode Studio" -and $_.NotAfter -gt (Get-Date).AddDays(30) } |
  Sort-Object NotAfter -Descending |
  Select-Object -First 1

if (-not $cert) {
  Write-Host "[cert] Creating RSA-4096 SHA-256 code-signing certificate (CN=RenNode Studio)..."
  $cert = New-SelfSignedCertificate `
    -Type CodeSigningCert `
    -Subject "CN=RenNode Studio, O=RenNode Studio" `
    -FriendlyName "RenNode Studio Code Signing" `
    -KeyAlgorithm RSA `
    -KeyLength 4096 `
    -HashAlgorithm SHA256 `
    -CertStoreLocation "Cert:\CurrentUser\My" `
    -NotAfter (Get-Date).AddYears(5) `
    -KeyExportPolicy Exportable
}

Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $secPass -Force | Out-Null
Export-Certificate -Cert $cert -FilePath $cerPath -Force | Out-Null
Write-Host "[cert] Exported: $pfxPath"
Write-Host "[cert] Exported: $cerPath"
Write-Host "[cert] Thumbprint: $($cert.Thumbprint)"

if ($TrustLocal) {
  Write-Host "[cert] Installing public certificate into CurrentUser\Root and CurrentUser\TrustedPublisher..."
  Import-Certificate -FilePath $cerPath -CertStoreLocation "Cert:\CurrentUser\Root" | Out-Null
  Import-Certificate -FilePath $cerPath -CertStoreLocation "Cert:\CurrentUser\TrustedPublisher" | Out-Null
  Write-Host "[cert] Local trust installed."
}
