# RenNode Studio Windows 코드 서명 및 설치 프로그램 가이드

## 1. 네이티브 설치 프로그램 구조 (외부 도구 불필요)

- 별도의 NSIS나 Electron 패키저 없이 **순수 C++20 + Win32 + COM + 내장 DEFLATE ZIP**으로 직접 제작했습니다.
- 빌드 실행: 프로젝트 루트의 [설치파일_빌드.bat](../../설치파일_빌드.bat) 또는 [build_installer.bat](./build_installer.bat)
- 생성 파일:
  - `rennode-native\build\RenNodeStudio.exe` (본체)
  - `rennode-native\build\Uninstall.exe` (제거 프로그램)
  - `rennode-native\dist\RenNodeStudio-Setup-1.0.0.exe` (단일 파일 Windows 설치 프로그램)

## 2. 로컬 코드 서명 (이 PC에서 즉시 신뢰)

- [sign_local_cert.ps1](./sign_local_cert.ps1)가 RSA-4096 SHA-256 Authenticode 인증서(`CN=RenNode Studio`)를 생성해 `installer\certs\RenNodeStudio-Local.pfx` 및 `.cer`로 저장합니다.
- `build_installer.bat`는 별도 환경 변수가 없으면 `installer\certs\RenNodeStudio-Local.pfx`를 자동 감지해 `RenNodeStudio.exe`, `Uninstall.exe`, `RenNodeStudio-Setup-1.0.0.exe` 모두에 SHA-256 + RFC 3161 타임스탬프 서명을 적용합니다.
- **이 PC에서 Windows 신뢰 상태(`Valid`)로 인식되게 하려면** [install_local_cert.bat](./install_local_cert.bat)를 한 번 실행해 Windows 보안 확인 창에서 **예(Y)**를 클릭하세요 (`CurrentUser\Root` 및 `CurrentUser\TrustedPublisher`에 공개 인증서 등록).
- `installer\certs\*.pfx` 개인키는 절대 외부 저장소(Git 등)에 업로드하지 마세요.

## 3. 외부 배포 시 Windows SmartScreen 경고 완전 제거 (상용 CA / Azure Trusted Signing)

자체 서명(Self-Signed) 인증서는 인증서를 수동으로 신뢰 등록한 PC에서는 완벽히 유효하지만, **인터넷을 통해 다른 사용자의 PC로 배포할 때** Windows SmartScreen("Windows의 PC 보호") 경고를 자동으로 없애려면 **Microsoft Trusted Root Program에 등재된 상용 코드 서명 인증서**가 필요합니다.

추천 옵션:
1. **Microsoft Azure Trusted Signing** (가장 저렴하고 즉시 SmartScreen 평판 확보 가능)
2. **EV / OV Authenticode 코드 서명 인증서** (DigiCert, Sectigo, GlobalSign 등 — 토큰/HSM 기반)

상용 인증서(`.pfx`/`.p12`)를 보유한 경우 환경 변수만 지정하고 `설치파일_빌드.bat`를 실행하면 자동으로 해당 인증서로 서명됩니다:

```bat
set SIGN_CERT_PFX=C:\secure\rennode-codesign.pfx
set SIGN_CERT_PASS=your-certificate-password
set SIGN_TIMESTAMP_URL=http://timestamp.digicert.com
call 설치파일_빌드.bat
```

## 4. 서명 검증 명령

```powershell
Get-AuthenticodeSignature "rennode-native\build\RenNodeStudio.exe" | Format-List
Get-AuthenticodeSignature "rennode-native\dist\RenNodeStudio-Setup-1.0.0.exe" | Format-List
```
