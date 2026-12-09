; RenNode Studio (Native Windows Edition) NSIS Installer Script
; Supports Korean, English, Japanese, Simplified Chinese, and Traditional Chinese.
; Includes optional Ren'Py SDK installation via `RenNodeStudio.exe --install-renpy-sdk`.

Unicode True
!define APP_NAME "RenNode Studio"
!define APP_VERSION "1.1.0"
!define APP_PUBLISHER "RenNode Studio"
!define APP_EXE "RenNodeStudio.exe"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\RenNodeStudio"

Name "${APP_NAME} ${APP_VERSION}"
OutFile "..\dist\RenNodeStudio-Setup-${APP_VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\RenNodeStudio"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"

!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
Page custom RnSdkPageCreate RnSdkPageLeave
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Korean"
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Japanese"
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "TradChinese"

Var RnSdkYes
Var RnSdkNo
Var RnInstallSdk

Function .onInit
  !insertmacro MUI_LANGDLL_DISPLAY
  StrCpy $RnInstallSdk "1"
FunctionEnd

Function RnSdkTexts
  ${If} $LANGUAGE == 1042
    StrCpy $R0 "Ren'Py SDK"
    StrCpy $R1 "게임 빌드에 필요한 구성 요소"
    StrCpy $R2 "게임 빌드를 위한 필수 파일인 Ren'Py를 함께 설치할까요?$\r$\n$\r$\nGitHub(renpy/renpy)에서 이 앱이 지원하는 최신 릴리스(약 120MB)를 내려받아 설치합니다. 설치하지 않으면 Ren'Py SDK는 설치되지 않으며, 나중에 앱의 [앱 설정 → Ren'Py SDK]에서 설치할 수 있습니다. SDK가 연결되지 않으면 게임을 내보낼 수 없습니다."
    StrCpy $R3 "예, Ren'Py를 함께 설치합니다 (권장)"
    StrCpy $R4 "아니요, 설치하지 않습니다"
    StrCpy $R5 "Ren'Py SDK를 내려받아 설치하는 중..."
    Return
  ${EndIf}
  ${If} $LANGUAGE == 1041
    StrCpy $R0 "Ren'Py SDK"
    StrCpy $R1 "ゲームのビルドに必要なコンポーネント"
    StrCpy $R2 "ゲームのビルドに必要な Ren'Py も一緒にインストールしますか？$\r$\n$\r$\nGitHub (renpy/renpy) から、このアプリが対応する最新リリース（約 120MB）をダウンロードしてインストールします。インストールしない場合 Ren'Py SDK は導入されませんが、後でアプリの［アプリ設定 → Ren'Py SDK］からインストールできます。"
    StrCpy $R3 "はい、Ren'Py も一緒にインストールします（推奨）"
    StrCpy $R4 "いいえ、インストールしません"
    StrCpy $R5 "Ren'Py SDK をダウンロードしてインストールしています..."
    Return
  ${EndIf}
  ${If} $LANGUAGE == 2052
    StrCpy $R0 "Ren'Py SDK"
    StrCpy $R1 "构建游戏所需的组件"
    StrCpy $R2 "是否同时安装构建游戏所必需的 Ren'Py？$\r$\n$\r$\n将从 GitHub (renpy/renpy) 下载并安装本应用支持的最新版本（约 120MB）。如果不安装，之后可以在应用的［应用设置 → Ren'Py SDK］中安装。"
    StrCpy $R3 "是，同时安装 Ren'Py（推荐）"
    StrCpy $R4 "否，不安装"
    StrCpy $R5 "正在下载并安装 Ren'Py SDK..."
    Return
  ${EndIf}
  ${If} $LANGUAGE == 1028
    StrCpy $R0 "Ren'Py SDK"
    StrCpy $R1 "建置遊戲所需的元件"
    StrCpy $R2 "是否同時安裝建置遊戲所必需的 Ren'Py？$\r$\n$\r$\n將從 GitHub (renpy/renpy) 下載並安裝本應用程式支援的最新版本（約 120MB）。若不安裝，之後可以在應用程式的［應用程式設定 → Ren'Py SDK］中安裝。"
    StrCpy $R3 "是，同時安裝 Ren'Py（建議）"
    StrCpy $R4 "否，不安裝"
    StrCpy $R5 "正在下載並安裝 Ren'Py SDK..."
    Return
  ${EndIf}
  StrCpy $R0 "Ren'Py SDK"
  StrCpy $R1 "Component required to build games"
  StrCpy $R2 "Install Ren'Py, which is required to build games, as well?$\r$\n$\r$\nThe newest release supported by this app (about 120 MB) will be downloaded from GitHub (renpy/renpy) and installed. You can also install it later under [App settings -> Ren'Py SDK]."
  StrCpy $R3 "Yes, install Ren'Py as well (recommended)"
  StrCpy $R4 "No, do not install it"
  StrCpy $R5 "Downloading and installing the Ren'Py SDK..."
FunctionEnd

Function RnSdkPageCreate
  Call RnSdkTexts
  !insertmacro MUI_HEADER_TEXT "$R0" "$R1"
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 72u "$R2"
  Pop $0
  ${NSD_CreateRadioButton} 0 80u 100% 14u "$R3"
  Pop $RnSdkYes
  ${NSD_CreateRadioButton} 0 98u 100% 14u "$R4"
  Pop $RnSdkNo
  ${If} $RnInstallSdk == "0"
    ${NSD_Check} $RnSdkNo
  ${Else}
    ${NSD_Check} $RnSdkYes
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function RnSdkPageLeave
  ${NSD_GetState} $RnSdkYes $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $RnInstallSdk "1"
  ${Else}
    StrCpy $RnInstallSdk "0"
  ${EndIf}
FunctionEnd

Section "RenNode Studio" SecMain
  SetOutPath "$INSTDIR"
  File "..\build\${APP_EXE}"
  File "..\build\THIRD_PARTY_LICENSES.txt"

  SetOutPath "$INSTDIR\locales"
  File "..\build\locales\*.json"

  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; Shortcuts
  CreateDirectory "$SMPROGRAMS\${APP_NAME}"
  CreateShortcut "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"
  CreateShortcut "$SMPROGRAMS\${APP_NAME}\Uninstall ${APP_NAME}.lnk" "$INSTDIR\Uninstall.exe"
  CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"

  ; Add/Remove Programs registration
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE}"
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1

  ${If} $RnInstallSdk == "1"
    Call RnSdkTexts
    DetailPrint "$R5"
    ExecWait '"$INSTDIR\${APP_EXE}" --install-renpy-sdk' $0
  ${EndIf}
SectionEnd

Section "Uninstall"
  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\THIRD_PARTY_LICENSES.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir /r "$INSTDIR\locales"
  RMDir "$INSTDIR"

  Delete "$DESKTOP\${APP_NAME}.lnk"
  RMDir /r "$SMPROGRAMS\${APP_NAME}"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd
