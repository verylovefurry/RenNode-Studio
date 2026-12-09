// RenNode Studio Native Windows Installer & Uninstaller
// Styled in Direct2D/DirectWrite using the exact RenNode Studio design tokens (Theme.h).
// Zero third-party dependencies: pure C++20 + Win32 + Direct2D + DirectWrite + COM + ZipReader.

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "../src/Gfx.h"
#include "../src/Icons.h"
#include "../src/Theme.h"
#include "../src/Utf.h"
#include "../src/Zip.h"

namespace fs = std::filesystem;

namespace {

constexpr wchar_t kAppName[] = L"RenNode Studio";
constexpr wchar_t kAppVersion[] = L"1.1.2";
constexpr wchar_t kPublisher[] = L"RenNode Studio";
constexpr wchar_t kAppExe[] = L"RenNodeStudio.exe";
constexpr wchar_t kUninstExe[] = L"Uninstall.exe";
constexpr wchar_t kRegUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\RenNodeStudio";
constexpr int kPayloadResId = 101;

constexpr UINT WM_WORK_PROGRESS = WM_APP + 1;
constexpr UINT WM_WORK_DONE = WM_APP + 2;

// Local token accents derived from Theme.h palette (no literal hex outside token block).
constexpr uint32_t kRoseHi = 0xFFF29B9F;
constexpr uint32_t kSurfaceBorder = theme::rule;
constexpr uint32_t kSurfaceHover = theme::paper3;

enum class Lang { Ko = 0, En = 1, Ja = 2, ZhCN = 3, ZhTW = 4 };
constexpr wchar_t const* kLangNames[] = {L"한국어", L"English", L"日本語", L"简体中文", L"繁體中文"};

struct Strings {
  const wchar_t* winTitle;
  const wchar_t* subtitle;
  const wchar_t* installHeading;
  const wchar_t* installSub;
  const wchar_t* dirLabel;
  const wchar_t* browseBtn;
  const wchar_t* chkDesktop;
  const wchar_t* chkStartMenu;
  const wchar_t* chkSdk;
  const wchar_t* chkSdkSub;
  const wchar_t* chkLaunch;
  const wchar_t* btnInstall;
  const wchar_t* btnRetry;
  const wchar_t* btnCancel;
  const wchar_t* btnFinish;
  const wchar_t* footerHint;
  const wchar_t* statusExtracting;
  const wchar_t* statusShortcuts;
  const wchar_t* statusSdk;
  const wchar_t* doneTitle;
  const wchar_t* doneSub;
  const wchar_t* failTitle;
  const wchar_t* pickFolderTitle;
  // Uninstaller
  const wchar_t* uninstWinTitle;
  const wchar_t* uninstHeading;
  const wchar_t* uninstBody;
  const wchar_t* uninstBtn;
  const wchar_t* uninstProgress;
  const wchar_t* uninstDoneTitle;
  const wchar_t* uninstDoneSub;
  const wchar_t* btnClose;
};

const Strings& GetStrings(Lang l) {
  static const Strings kKo = {
      L"RenNode Studio 설치",
      L"버전 1.1.2",
      L"RenNode Studio 설치",
      L"코딩 없이 Ren'Py 비주얼 노벨을 제작하는 네이티브 스튜디오를 설치합니다.",
      L"설치 경로",
      L"변경",
      L"바탕화면 바로가기 만들기",
      L"시작 메뉴 바로가기 만들기",
      L"Ren'Py SDK 함께 설치 (권장)",
      L"GitHub에서 지원 버전(약 120MB)을 내려받습니다. 나중에 앱 설정에서도 설치할 수 있습니다.",
      L"설치 완료 후 RenNode Studio 실행",
      L"설치 시작",
      L"다시 시도",
      L"취소",
      L"완료",
      L"사용자 폴더에 설치되며 관리자 권한이 필요하지 않습니다.",
      L"프로그램 파일을 설치하는 중",
      L"바로가기 및 앱 정보를 등록하는 중",
      L"Ren'Py SDK를 내려받아 설치하는 중",
      L"설치가 완료되었습니다",
      L"이제 RenNode Studio를 실행해 프로젝트를 시작할 수 있습니다.",
      L"설치 중 문제가 발생했습니다",
      L"RenNode Studio를 설치할 폴더를 선택하세요",
      L"RenNode Studio 제거",
      L"RenNode Studio 제거",
      L"이 PC에서 프로그램 파일과 바로가기를 제거합니다. 작성한 프로젝트 파일은 그대로 유지됩니다.",
      L"제거",
      L"프로그램 파일과 바로가기를 정리하는 중",
      L"제거가 완료되었습니다",
      L"RenNode Studio가 이 PC에서 정상적으로 제거되었습니다.",
      L"닫기",
  };
  static const Strings kEn = {
      L"RenNode Studio Setup",
      L"Version 1.1.2",
      L"Install RenNode Studio",
      L"Set up the native visual node studio for Ren'Py games on Windows.",
      L"Install location",
      L"Browse",
      L"Create Desktop shortcut",
      L"Create Start Menu shortcut",
      L"Install Ren'Py SDK (recommended)",
      L"Downloads the supported release (~120 MB) from GitHub. You can also install it later in Settings.",
      L"Launch RenNode Studio now",
      L"Install",
      L"Try again",
      L"Cancel",
      L"Finish",
      L"Installs for the current user without administrator privileges.",
      L"Extracting application files",
      L"Creating shortcuts and app registration",
      L"Downloading and installing Ren'Py SDK",
      L"Installation complete",
      L"RenNode Studio is ready to launch.",
      L"Installation could not finish",
      L"Choose installation folder for RenNode Studio",
      L"Uninstall RenNode Studio",
      L"Uninstall RenNode Studio",
      L"Removes the application files and shortcuts from this PC. Your project files will be kept.",
      L"Uninstall",
      L"Removing application files and shortcuts",
      L"Uninstall complete",
      L"RenNode Studio has been removed from this PC.",
      L"Close",
  };
  static const Strings kJa = {
      L"RenNode Studio インストール",
      L"バージョン 1.1.2",
      L"RenNode Studio をインストール",
      L"ノーコードで Ren'Py ビジュアルノベルを制作できるネイティブスタジオを導入します。",
      L"インストール先フォルダ",
      L"変更",
      L"デスクトップにショートカットを作成",
      L"スタートメニューにショートカットを作成",
      L"Ren'Py SDK も一緒にインストール（推奨）",
      L"GitHub から対応バージョン（約 120MB）を取得します。後からアプリ設定でも導入できます。",
      L"完了後に RenNode Studio を起動する",
      L"インストール",
      L"再試行",
      L"キャンセル",
      L"完了",
      L"ユーザーフォルダにインストールされ、管理者権限は不要です。",
      L"プログラムファイルを展開しています",
      L"ショートカットとアプリ情報を登録しています",
      L"Ren'Py SDK をダウンロードして導入しています",
      L"インストールが完了しました",
      L"RenNode Studio を起動して制作を始められます。",
      L"インストール中にエラーが発生しました",
      L"インストール先フォルダを選択",
      L"RenNode Studio アンインストール",
      L"RenNode Studio を削除",
      L"この PC からアプリ本体とショートカットを削除します。作成済みのプロジェクトは保持されます。",
      L"削除",
      L"アプリファイルとショートカットを削除しています",
      L"アンインストールが完了しました",
      L"RenNode Studio は正常に削除されました。",
      L"閉じる",
  };
  static const Strings kZhCN = {
      L"RenNode Studio 安装",
      L"版本 1.1.2",
      L"安装 RenNode Studio",
      L"安装原生 Windows 版无代码 Ren'Py 视觉小说制作工具。",
      L"安装目录",
      L"更改",
      L"创建桌面快捷方式",
      L"创建开始菜单快捷方式",
      L"同时安装 Ren'Py SDK（推荐）",
      L"从 GitHub 下载支持的版本（约 120MB），之后也可在应用设置中安装。",
      L"安装完成后启动 RenNode Studio",
      L"开始安装",
      L"重试",
      L"取消",
      L"完成",
      L"将安装至当前用户目录，无需管理员权限。",
      L"正在解压程序文件",
      L"正在创建快捷方式并注册应用",
      L"正在下载并安装 Ren'Py SDK",
      L"安装完成",
      L"现在可以启动 RenNode Studio 开始创作。",
      L"安装过程中发生错误",
      L"选择安装目录",
      L"卸载 RenNode Studio",
      L"卸载 RenNode Studio",
      L"将从此电脑移除程序文件和快捷方式，您的项目文件会被保留。",
      L"卸载",
      L"正在移除程序文件和快捷方式",
      L"卸载完成",
      L"RenNode Studio 已从此电脑移除。",
      L"关闭",
  };
  static const Strings kZhTW = {
      L"RenNode Studio 安裝",
      L"版本 1.1.2",
      L"安裝 RenNode Studio",
      L"安裝原生 Windows 版無程式碼 Ren'Py 視覺小說製作工具。",
      L"安裝資料夾",
      L"變更",
      L"建立桌面捷徑",
      L"建立開始功能表捷徑",
      L"同時安裝 Ren'Py SDK（建議）",
      L"從 GitHub 下載支援版本（約 120MB），之後也可在應用程式設定中安裝。",
      L"安裝完成後啟動 RenNode Studio",
      L"開始安裝",
      L"重試",
      L"取消",
      L"完成",
      L"將安裝至目前使用者資料夾，無需系統管理員權限。",
      L"正在解壓縮程式檔案",
      L"正在建立捷徑並註冊應用程式",
      L"正在下載並安裝 Ren'Py SDK",
      L"安裝完成",
      L"現在可以啟動 RenNode Studio 開始創作。",
      L"安裝過程中發生錯誤",
      L"選擇安裝資料夾",
      L"解除安裝 RenNode Studio",
      L"解除安裝 RenNode Studio",
      L"將從此電腦移除程式檔案與捷徑，您的專案檔案將會保留。",
      L"解除安裝",
      L"正在移除程式檔案與捷徑",
      L"解除安裝完成",
      L"RenNode Studio 已從此電腦移除。",
      L"關閉",
  };
  switch (l) {
    case Lang::Ko: return kKo;
    case Lang::En: return kEn;
    case Lang::Ja: return kJa;
    case Lang::ZhCN: return kZhCN;
    case Lang::ZhTW: return kZhTW;
  }
  return kKo;
}

Lang DetectDefaultLang() {
  LANGID id = GetUserDefaultUILanguage();
  WORD pri = PRIMARYLANGID(id);
  WORD sub = SUBLANGID(id);
  if (pri == LANG_KOREAN) return Lang::Ko;
  if (pri == LANG_JAPANESE) return Lang::Ja;
  if (pri == LANG_CHINESE) {
    if (sub == SUBLANG_CHINESE_TRADITIONAL || sub == SUBLANG_CHINESE_HONGKONG || sub == SUBLANG_CHINESE_MACAU) return Lang::ZhTW;
    return Lang::ZhCN;
  }
  return Lang::En;
}

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
  PWSTR p = nullptr;
  std::wstring out;
  if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) {
    out = p;
    CoTaskMemFree(p);
  }
  return out;
}

std::wstring DefaultInstallDir() {
  std::wstring local = KnownFolder(FOLDERID_LocalAppData);
  if (local.empty()) local = L"C:\\Program Files";
  return (fs::path(local) / L"Programs" / L"RenNodeStudio").wstring();
}

std::wstring SelfExePath() {
  std::wstring buf(MAX_PATH, L'\0');
  for (;;) {
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0) return {};
    if (n < buf.size() - 1) {
      buf.resize(n);
      return buf;
    }
    buf.resize(buf.size() * 2);
  }
}

bool CreateShortcut(const fs::path& lnkPath, const fs::path& targetPath, const fs::path& workDir, const std::wstring& desc) {
  IShellLinkW* link = nullptr;
  if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) || !link) return false;
  link->SetPath(targetPath.c_str());
  link->SetWorkingDirectory(workDir.c_str());
  link->SetDescription(desc.c_str());
  link->SetIconLocation(targetPath.c_str(), 0);
  IPersistFile* pf = nullptr;
  bool ok = false;
  if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&pf))) && pf) {
    std::error_code ec;
    fs::create_directories(lnkPath.parent_path(), ec);
    ok = SUCCEEDED(pf->Save(lnkPath.c_str(), TRUE));
    pf->Release();
  }
  link->Release();
  return ok;
}

bool WriteUninstallRegistry(const fs::path& dir, DWORD estimatedKb) {
  HKEY hk = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegUninstallKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) != ERROR_SUCCESS) return false;
  auto setStr = [&](const wchar_t* name, const std::wstring& val) {
    RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()),
                   static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
  };
  auto setDw = [&](const wchar_t* name, DWORD v) {
    RegSetValueExW(hk, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
  };
  std::wstring exe = (dir / kAppExe).wstring();
  std::wstring uninst = L"\"" + (dir / kUninstExe).wstring() + L"\"";
  setStr(L"DisplayName", kAppName);
  setStr(L"DisplayVersion", kAppVersion);
  setStr(L"Publisher", kPublisher);
  setStr(L"InstallLocation", dir.wstring());
  setStr(L"UninstallString", uninst);
  setStr(L"QuietUninstallString", uninst + L" --silent");
  setStr(L"DisplayIcon", exe + L",0");
  setDw(L"EstimatedSize", estimatedKb);
  setDw(L"NoModify", 1);
  setDw(L"NoRepair", 1);
  RegCloseKey(hk);
  return true;
}

void RemoveUninstallRegistry() {
  RegDeleteTreeW(HKEY_CURRENT_USER, kRegUninstallKey);
}

bool SafeEntryRelPath(const std::string& name, fs::path& outRel) {
  if (name.empty() || name[0] == '/' || name[0] == '\\') return false;
  if (name.find(':') != std::string::npos) return false;
  fs::path rel = fs::path(Widen(name)).lexically_normal();
  for (const auto& part : rel) {
    if (part == L"..") return false;
  }
  outRel = rel;
  return !outRel.empty();
}

struct Options {
  fs::path dir;
  bool desktopShortcut = true;
  bool startMenuShortcut = true;
  bool installSdk = true;
  bool writeRegistry = true;
  bool launchAfter = true;
  bool silent = false;
  bool uninstall = false;
};

#ifndef RENNODE_UNINSTALLER_ONLY
bool RunInstallWork(const Options& opt, Lang lang,
                    const std::function<void(int, const std::wstring&)>& onProgress, std::wstring& errOut) {
  const Strings& S = GetStrings(lang);
  onProgress(6, S.statusExtracting);

  HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(kPayloadResId), RT_RCDATA);
  if (!res) {
    errOut = L"Embedded installation payload not found.";
    return false;
  }
  DWORD sz = SizeofResource(nullptr, res);
  HGLOBAL hmem = LoadResource(nullptr, res);
  const auto* bytes = hmem ? static_cast<const uint8_t*>(LockResource(hmem)) : nullptr;
  if (!bytes || sz < 22) {
    errOut = L"Embedded installation payload is invalid.";
    return false;
  }

  ZipReader zr;
  if (!zr.openMemory(bytes, sz)) {
    errOut = L"Failed to read installation archive.";
    return false;
  }

  std::error_code ec;
  fs::create_directories(opt.dir, ec);
  if (ec) {
    errOut = L"Cannot create installation folder: " + opt.dir.wstring();
    return false;
  }

  const auto& entries = zr.entries();
  uint64_t totalBytes = 0;
  size_t idx = 0;
  std::vector<uint8_t> buf;
  for (const auto& e : entries) {
    ++idx;
    if (e.isDir) continue;
    fs::path rel;
    if (!SafeEntryRelPath(e.name, rel)) continue;
    fs::path dst = opt.dir / rel;
    fs::create_directories(dst.parent_path(), ec);
    if (!zr.read(e, buf)) {
      errOut = L"Failed to extract file: " + Widen(e.name);
      return false;
    }
    std::ofstream out(dst, std::ios::binary | std::ios::trunc);
    if (!out) {
      errOut = L"Cannot write file (close RenNode Studio if running): " + dst.wstring();
      return false;
    }
    if (!buf.empty()) out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    if (!out.good()) {
      errOut = L"Disk write error: " + dst.wstring();
      return false;
    }
    totalBytes += buf.size();
    int pct = 10 + static_cast<int>((idx * 55) / std::max<size_t>(1, entries.size()));
    onProgress(pct, S.statusExtracting);
  }

  onProgress(70, S.statusShortcuts);
  fs::path appExe = opt.dir / kAppExe;
  fs::path uninstExe = opt.dir / kUninstExe;

  if (opt.desktopShortcut) {
    std::wstring desktop = KnownFolder(FOLDERID_Desktop);
    if (!desktop.empty()) CreateShortcut(fs::path(desktop) / L"RenNode Studio.lnk", appExe, opt.dir, kAppName);
  }
  if (opt.startMenuShortcut) {
    std::wstring progs = KnownFolder(FOLDERID_Programs);
    if (!progs.empty()) {
      fs::path smDir = fs::path(progs) / kAppName;
      CreateShortcut(smDir / L"RenNode Studio.lnk", appExe, opt.dir, kAppName);
      if (fs::exists(uninstExe, ec)) {
        CreateShortcut(smDir / L"Uninstall RenNode Studio.lnk", uninstExe, opt.dir, L"Uninstall RenNode Studio");
      }
    }
  }
  if (opt.writeRegistry) {
    WriteUninstallRegistry(opt.dir, static_cast<DWORD>(std::max<uint64_t>(1, totalBytes / 1024)));
  }

  if (opt.installSdk && fs::exists(appExe, ec)) {
    onProgress(80, S.statusSdk);
    std::wstring cmd = L"\"" + appExe.wstring() + L"\" --install-renpy-sdk";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    if (CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, opt.dir.c_str(), &si, &pi)) {
      WaitForSingleObject(pi.hProcess, 10 * 60 * 1000);
      CloseHandle(pi.hThread);
      CloseHandle(pi.hProcess);
    }
  }

  onProgress(100, S.doneTitle);
  return true;
}
#endif

void ScheduleSelfDeleteIfNeeded(const fs::path& dir) {
  std::error_code ec;
  fs::path self = SelfExePath();
  fs::path targetUninst = dir / kUninstExe;
  if (fs::exists(targetUninst, ec) && _wcsicmp(self.c_str(), targetUninst.c_str()) == 0) {
    std::wstring cmd = L"cmd.exe /c ping 127.0.0.1 -n 2 >nul & del /f /q \"" + targetUninst.wstring() +
                       L"\" & rmdir \"" + dir.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    if (CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
      CloseHandle(pi.hThread);
      CloseHandle(pi.hProcess);
    }
  } else {
    fs::remove(targetUninst, ec);
    fs::remove(dir, ec);
  }
}

bool RunUninstallWork(const Options& opt, Lang lang,
                      const std::function<void(int, const std::wstring&)>& onProgress) {
  const Strings& S = GetStrings(lang);
  fs::path self = SelfExePath();
  fs::path dir = opt.dir.empty() ? self.parent_path() : opt.dir;

  onProgress(20, S.uninstProgress);
  std::error_code ec;
  fs::remove(dir / kAppExe, ec);
  fs::remove(dir / L"THIRD_PARTY_LICENSES.txt", ec);
  fs::remove_all(dir / L"locales", ec);

  onProgress(60, S.uninstProgress);
  if (opt.desktopShortcut) {
    std::wstring desktop = KnownFolder(FOLDERID_Desktop);
    if (!desktop.empty()) fs::remove(fs::path(desktop) / L"RenNode Studio.lnk", ec);
  }
  if (opt.startMenuShortcut) {
    std::wstring progs = KnownFolder(FOLDERID_Programs);
    if (!progs.empty()) fs::remove_all(fs::path(progs) / kAppName, ec);
  }
  if (opt.writeRegistry) RemoveUninstallRegistry();

  onProgress(100, S.uninstDoneTitle);
  return true;
}

// ---------------------------------------------------------------------------------------------------
// Direct2D Frameless Setup & Uninstall Window (matching RenNode Studio's dark atelier design system)

class SetupWindow {
 public:
  SetupWindow(bool uninstallerMode, Lang initialLang, Options initialOpt)
      : uninstaller_(uninstallerMode), lang_(initialLang), opt_(std::move(initialOpt)) {
    if (opt_.dir.empty()) {
      opt_.dir = uninstaller_ ? fs::path(SelfExePath()).parent_path() : fs::path(DefaultInstallDir());
    }
  }

  ~SetupWindow() {
    if (worker_.joinable()) worker_.join();
  }

  bool create(HINSTANCE inst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = uninstaller_ ? L"RenNodeUninstallD2D" : L"RenNodeSetupD2D";
    RegisterClassExW(&wc);

    HDC scr = GetDC(nullptr);
    int sysDpi = scr ? GetDeviceCaps(scr, LOGPIXELSX) : 96;
    if (scr) ReleaseDC(nullptr, scr);
    if (sysDpi <= 0) sysDpi = 96;

    const int dipW = uninstaller_ ? 500 : 584;
    const int dipH = uninstaller_ ? 324 : 476;
    int pxW = MulDiv(dipW, sysDpi, 96);
    int pxH = MulDiv(dipH, sysDpi, 96);
    int x = (GetSystemMetrics(SM_CXSCREEN) - pxW) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - pxH) / 2;

    DWORD style = WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN;
    hwnd_ = CreateWindowExW(0, wc.lpszClassName, uninstaller_ ? GetStrings(lang_).uninstWinTitle : GetStrings(lang_).winTitle,
                            style, x, y, pxW, pxH, nullptr, nullptr, inst, this);
    if (!hwnd_) return false;

    // Subtle Windows 11 rounded corners + dark borderless shadow (matches MainWindow).
    DWORD pref = 2;  // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &pref, sizeof(pref));
    MARGINS m{0, 0, 0, 1};
    DwmExtendFrameIntoClientArea(hwnd_, &m);

    if (!gfx_.init(hwnd_)) return false;
    gfx_.setDpi(static_cast<float>(GetDpiForWindow(hwnd_)));

    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    return true;
  }

 private:
  enum class Stage { Ready, Working, Done, Error };

  struct Hit {
    std::string id;
    RectF rect;
    std::function<void()> act;
    bool enabled = true;
  };

  float px2dip(int v) const { return v * 96.0f / gfx_.dpi(); }
  void invalidate() {
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
  }

  void pickFolder() {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) || !dlg) return;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(GetStrings(lang_).pickFolderTitle);
    if (SUCCEEDED(dlg->Show(hwnd_))) {
      IShellItem* item = nullptr;
      if (SUCCEEDED(dlg->GetResult(&item)) && item) {
        PWSTR p = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
          opt_.dir = p;
          CoTaskMemFree(p);
        }
        item->Release();
      }
    }
    dlg->Release();
    invalidate();
  }

  void startWork() {
    if (stage_ == Stage::Working) return;
    if (stage_ == Stage::Done) {
      if (!uninstaller_ && opt_.launchAfter) {
        fs::path exe = opt_.dir / kAppExe;
        ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, opt_.dir.c_str(), SW_SHOWNORMAL);
      }
      if (uninstaller_) ScheduleSelfDeleteIfNeeded(opt_.dir);
      DestroyWindow(hwnd_);
      return;
    }

    stage_ = Stage::Working;
    langMenuOpen_ = false;
    progress_ = 5;
    errorText_.clear();
    statusText_ = uninstaller_ ? GetStrings(lang_).uninstProgress : GetStrings(lang_).statusExtracting;
    invalidate();

    Options copyOpt = opt_;
    Lang curLang = lang_;
    bool isUninst = uninstaller_;
    HWND target = hwnd_;
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([copyOpt, curLang, isUninst, target] {
      CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
      auto report = [target](int pct, const std::wstring& msg) {
        auto* s = new std::wstring(msg);
        PostMessageW(target, WM_WORK_PROGRESS, static_cast<WPARAM>(pct), reinterpret_cast<LPARAM>(s));
      };
      std::wstring err;
      bool ok = false;
      if (isUninst) {
        ok = RunUninstallWork(copyOpt, curLang, report);
      } else {
#ifndef RENNODE_UNINSTALLER_ONLY
        ok = RunInstallWork(copyOpt, curLang, report, err);
#else
        ok = false;
#endif
      }
      auto* errCopy = new std::wstring(err);
      PostMessageW(target, WM_WORK_DONE, ok ? 1 : 0, reinterpret_cast<LPARAM>(errCopy));
      CoUninitialize();
    });
  }

  void addHit(const std::string& id, const RectF& r, std::function<void()> act, bool enabled = true) {
    hits_.push_back({id, r, std::move(act), enabled});
  }

  const Hit* hitAt(float x, float y) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
      if (it->rect.contains(x, y)) return &*it;
    }
    return nullptr;
  }

  void drawCheckboxRow(const std::string& id, const RectF& r, bool checked, const wchar_t* label, const wchar_t* sub,
                       bool enabled, std::function<void()> onToggle) {
    Gfx& g = gfx_;
    bool hv = enabled && !langMenuOpen_ && r.contains(mouseX_, mouseY_);
    if (hv) g.fillRect(r, kSurfaceHover);

    float cy = sub ? (r.y + 22.0f) : (r.y + r.h * 0.5f);
    RectF box{r.x + 16.0f, cy - 9.0f, 18.0f, 18.0f};
    g.fillRound(box, 5.0f, checked ? theme::accent : theme::paper);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1.0f, box.h - 1.0f}, 5.0f,
                  checked ? theme::accent : hv ? theme::ruleStrong : theme::rule);
    if (checked) DrawGlyph(g, Glyph::Check, box.x + 9.0f, box.y + 9.0f, 12.0f, theme::accentInk);

    float tx0 = box.right() + 12.0f;
    float tw = r.right() - tx0 - 16.0f;
    if (sub) {
      g.text(label, {tx0, r.y + 11.0f, tw, 20.0f}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
      g.textBlock(sub, {tx0, r.y + 33.0f, tw, 34.0f}, {12.0f}, theme::muted, 16.5f, 2);
    } else {
      g.text(label, {tx0, r.y, tw, r.h}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
    }
    if (enabled) addHit(id, r, std::move(onToggle));
  }

  void drawButton(const std::string& id, const RectF& r, const wchar_t* label, bool primary, bool danger, bool enabled,
                  std::function<void()> act, Glyph glyph = Glyph::Play, bool hasGlyph = false) {
    Gfx& g = gfx_;
    bool hv = enabled && !langMenuOpen_ && r.contains(mouseX_, mouseY_);
    bool pr = enabled && pressedId_ == id && hv;
    RectF dr = pr ? RectF{r.x, r.y + 1.0f, r.w, r.h} : r;
    float rad = primary ? (dr.h * 0.5f) : theme::radiusInner;

    uint32_t bg = theme::paper3;
    uint32_t fg = theme::ink2;
    if (primary) {
      if (danger) bg = hv ? kRoseHi : theme::rose;
      else bg = hv ? theme::accentHi : theme::accent;
      fg = theme::accentInk;
    } else {
      bg = hv ? theme::paper4 : theme::paper3;
      fg = hv ? theme::ink : theme::ink2;
    }

    if (!enabled) g.pushOpacity(0.45f);
    g.fillRound(dr, rad, bg);
    if (!primary) {
      g.strokeRound({dr.x + 0.5f, dr.y + 0.5f, dr.w - 1.0f, dr.h - 1.0f}, rad, hv ? theme::ruleStrong : theme::rule);
    }
    TextStyle st{13.5f, primary ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM};
    if (hasGlyph) {
      float tw = g.measure(label, st);
      float x0 = dr.x + (dr.w - tw - 20.0f) * 0.5f;
      DrawGlyph(g, glyph, x0 + 7.0f, dr.y + dr.h * 0.5f, 13.5f, fg);
      g.text(label, {x0 + 20.0f, dr.y, tw + 2.0f, dr.h}, st, fg);
    } else {
      g.text(label, dr, st, fg, TextAlign::Center);
    }
    if (!enabled) g.popOpacity();
    if (enabled) addHit(id, r, std::move(act));
  }

  void paint() {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    width_ = px2dip(rc.right - rc.left);
    height_ = px2dip(rc.bottom - rc.top);

    if (!gfx_.beginDraw()) return;
    Gfx& g = gfx_;
    hits_.clear();
    const Strings& S = GetStrings(lang_);

    // Base ground
    g.clear(theme::paper);

    // ---- Custom Frameless Header (47 DIPs, identical to RenNode Studio MainWindow)
    const float hh = theme::headerHeight;
    g.fillRect({0, 0, width_, hh}, theme::paper2);
    g.line(0, hh - 0.5f, width_, hh - 0.5f, theme::rule);

    // Brand mark (pixel-matched to MainWindow.cpp:1022-1026)
    RectF mark{14.0f, (hh - 26.0f) * 0.5f, 26.0f, 26.0f};
    g.fillRound(mark, 7.0f, theme::accent);
    g.text(L"R", mark, {14.0f, DWRITE_FONT_WEIGHT_BOLD}, theme::accentInk, TextAlign::Center);
    g.text(kAppName, {48.0f, 7.0f, 170.0f, 18.0f}, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(S.subtitle, {48.0f, 24.0f, 170.0f, 16.0f}, {11.5f}, theme::muted);

    // Caption buttons (Minimize + Close)
    const float cw = theme::captionButtonWidth;
    capClose_ = {width_ - cw, 0, cw, hh};
    capMin_ = {width_ - cw * 2.0f, 0, cw, hh};
    bool minHv = !langMenuOpen_ && capMin_.contains(mouseX_, mouseY_);
    bool clsHv = !langMenuOpen_ && capClose_.contains(mouseX_, mouseY_);
    if (minHv) g.fillRect(capMin_, theme::paper3);
    g.line(capMin_.x + cw * 0.5f - 5.0f, hh * 0.5f, capMin_.x + cw * 0.5f + 5.0f, hh * 0.5f, theme::ink2);
    addHit("cap:min", capMin_, [this] { ShowWindow(hwnd_, SW_MINIMIZE); });

    if (clsHv && stage_ != Stage::Working) g.fillRect(capClose_, theme::closeHover);
    uint32_t clsCol = (clsHv && stage_ != Stage::Working) ? 0xFFFFFFFF : (stage_ == Stage::Working ? theme::faint : theme::ink2);
    float cx = capClose_.x + cw * 0.5f, cy = hh * 0.5f;
    g.line(cx - 5.0f, cy - 5.0f, cx + 5.0f, cy + 5.0f, clsCol);
    g.line(cx + 5.0f, cy - 5.0f, cx - 5.0f, cy + 5.0f, clsCol);
    addHit("cap:close", capClose_, [this] {
      if (stage_ == Stage::Working) return;
      if (uninstaller_ && stage_ == Stage::Done) ScheduleSelfDeleteIfNeeded(opt_.dir);
      DestroyWindow(hwnd_);
    }, stage_ != Stage::Working);

    // Language selector pill in header (left of caption buttons)
    {
      std::wstring curLang = kLangNames[static_cast<int>(lang_)];
      float lw = g.measure(curLang, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 48.0f;
      langBtn_ = {capMin_.x - 10.0f - lw, (hh - 28.0f) * 0.5f, lw, 28.0f};
      bool lhv = (stage_ != Stage::Working) && langBtn_.contains(mouseX_, mouseY_);
      g.fillRound(langBtn_, 7.0f, langMenuOpen_ ? theme::paper4 : lhv ? theme::paper3 : theme::paper2);
      g.strokeRound({langBtn_.x + 0.5f, langBtn_.y + 0.5f, langBtn_.w - 1.0f, langBtn_.h - 1.0f}, 7.0f,
                    langMenuOpen_ ? theme::accent : lhv ? theme::ruleStrong : theme::rule);
      DrawGlyph(g, Glyph::Languages, langBtn_.x + 14.0f, langBtn_.y + 14.0f, 13.0f, theme::ink2);
      g.text(curLang, {langBtn_.x + 26.0f, langBtn_.y, lw - 44.0f, langBtn_.h}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
      DrawGlyph(g, Glyph::ChevronDown, langBtn_.right() - 12.0f, langBtn_.y + 14.0f, 12.0f, theme::muted);
      addHit("hdr:lang", langBtn_, [this] { langMenuOpen_ = !langMenuOpen_; }, stage_ != Stage::Working);
    }

    // ---- Main Content (equal 24px left/right edges)
    const float pad = 24.0f;
    const float contentW = width_ - pad * 2.0f;
    const float footerH = 66.0f;
    const float footerY = height_ - footerH;

    if (uninstaller_) {
      paintUninstallerBody(pad, hh + 24.0f, contentW, footerY - hh - 40.0f);
    } else {
      paintInstallerBody(pad, hh + 22.0f, contentW, footerY - hh - 36.0f);
    }

    // ---- Footer Bar
    g.fillRect({0, footerY, width_, footerH}, theme::paper2);
    g.line(0, footerY + 0.5f, width_, footerY + 0.5f, theme::rule);
    paintFooter(pad, footerY, contentW, footerH);

    // ---- Language dropdown overlay (drawn last so it sits cleanly above content)
    if (langMenuOpen_) {
      float mw = 132.0f;
      float rowH = 32.0f;
      float mh = rowH * 5.0f + 10.0f;
      langMenuRect_ = {langBtn_.right() - mw, langBtn_.bottom() + 4.0f, mw, mh};
      g.fillRound(langMenuRect_, theme::radiusInner, theme::paper3);
      g.strokeRound({langMenuRect_.x + 0.5f, langMenuRect_.y + 0.5f, langMenuRect_.w - 1.0f, langMenuRect_.h - 1.0f},
                    theme::radiusInner, theme::ruleStrong);
      for (int i = 0; i < 5; ++i) {
        RectF row{langMenuRect_.x + 5.0f, langMenuRect_.y + 5.0f + i * rowH, langMenuRect_.w - 10.0f, rowH};
        bool sel = static_cast<int>(lang_) == i;
        bool hv = row.contains(mouseX_, mouseY_);
        if (sel) g.fillRound(row, 6.0f, theme::accentSoft);
        else if (hv) g.fillRound(row, 6.0f, theme::paper4);
        g.text(kLangNames[i], {row.x + 10.0f, row.y, row.w - 20.0f, row.h}, {13.0f, sel ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL},
               sel ? theme::accent : theme::ink);
        addHit("lang:" + std::to_string(i), row, [this, i] {
          lang_ = static_cast<Lang>(i);
          langMenuOpen_ = false;
          SetWindowTextW(hwnd_, uninstaller_ ? GetStrings(lang_).uninstWinTitle : GetStrings(lang_).winTitle);
        });
      }
    }

    // Subtle 1px outer frame hairline
    g.strokeRect({0.5f, 0.5f, width_ - 1.0f, height_ - 1.0f}, kSurfaceBorder, 1.0f);

    if (!gfx_.endDraw()) invalidate();
  }

  void paintInstallerBody(float x, float y, float w, float h) {
    Gfx& g = gfx_;
    const Strings& S = GetStrings(lang_);

    if (stage_ == Stage::Done) {
      float cy = y + 32.0f;
      g.fillCircle(x + 22.0f, cy + 22.0f, 22.0f, theme::accentSoft);
      DrawGlyph(g, Glyph::CheckCircle, x + 22.0f, cy + 22.0f, 24.0f, theme::accent);
      g.text(S.doneTitle, {x + 58.0f, cy + 2.0f, w - 58.0f, 26.0f}, {20.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
      g.text(S.doneSub, {x + 58.0f, cy + 30.0f, w - 58.0f, 20.0f}, {13.0f}, theme::muted);

      RectF loc{x, cy + 72.0f, w, 40.0f};
      g.fillRound(loc, theme::radiusInner, theme::paper2);
      g.strokeRound({loc.x + 0.5f, loc.y + 0.5f, loc.w - 1.0f, loc.h - 1.0f}, theme::radiusInner, theme::rule);
      DrawGlyph(g, Glyph::Folder, loc.x + 18.0f, loc.y + 20.0f, 14.0f, theme::accent);
      g.text(opt_.dir.wstring(), {loc.x + 36.0f, loc.y, loc.w - 48.0f, loc.h}, {12.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink2);

      RectF launchCard{x, loc.bottom() + 16.0f, w, 48.0f};
      g.fillRound(launchCard, theme::radiusCard, theme::paper2);
      g.strokeRound({launchCard.x + 0.5f, launchCard.y + 0.5f, launchCard.w - 1.0f, launchCard.h - 1.0f}, theme::radiusCard, theme::rule);
      g.pushClip(launchCard);
      drawCheckboxRow("chk:launch", launchCard, opt_.launchAfter, S.chkLaunch, nullptr, true,
                      [this] { opt_.launchAfter = !opt_.launchAfter; });
      g.popClip();
      (void)h;
      return;
    }

    // Heading & one clear sentence
    g.text(S.installHeading, {x, y, w, 28.0f}, {20.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(S.installSub, {x, y + 30.0f, w, 20.0f}, {13.0f}, theme::muted);

    bool editable = (stage_ == Stage::Ready || stage_ == Stage::Error);
    if (!editable) g.pushOpacity(0.55f);

    // Install location row
    float ly = y + 66.0f;
    g.text(S.dirLabel, {x, ly, w, 18.0f}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink2);
    float btnW = 90.0f;
    RectF pathBox{x, ly + 22.0f, w - btnW - 8.0f, 36.0f};
    bool phv = editable && !langMenuOpen_ && pathBox.contains(mouseX_, mouseY_);
    g.fillRound(pathBox, theme::radiusInner, theme::paper2);
    g.strokeRound({pathBox.x + 0.5f, pathBox.y + 0.5f, pathBox.w - 1.0f, pathBox.h - 1.0f}, theme::radiusInner,
                  phv ? theme::ruleStrong : theme::rule);
    DrawGlyph(g, Glyph::Folder, pathBox.x + 16.0f, pathBox.y + 18.0f, 14.0f, theme::muted);
    g.text(opt_.dir.wstring(), {pathBox.x + 34.0f, pathBox.y, pathBox.w - 44.0f, pathBox.h}, {12.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink);
    if (editable) addHit("dir:box", pathBox, [this] { pickFolder(); });

    drawButton("dir:browse", {pathBox.right() + 8.0f, ly + 22.0f, btnW, 36.0f}, S.browseBtn, false, false, editable,
               [this] { pickFolder(); }, Glyph::FolderOpen, true);

    // Single flat options panel with subtle 1px hairlines (no cards inside cards)
    float oy = ly + 74.0f;
    const float r1 = 44.0f, r2 = 44.0f, r3 = 72.0f;
    RectF panel{x, oy, w, r1 + r2 + r3};
    g.fillRound(panel, theme::radiusCard, theme::paper2);
    g.pushClip(panel);
    drawCheckboxRow("chk:desk", {panel.x, panel.y, panel.w, r1}, opt_.desktopShortcut, S.chkDesktop, nullptr, editable,
                    [this] { opt_.desktopShortcut = !opt_.desktopShortcut; });
    g.line(panel.x + 16.0f, panel.y + r1, panel.right() - 16.0f, panel.y + r1, theme::rule);
    drawCheckboxRow("chk:start", {panel.x, panel.y + r1, panel.w, r2}, opt_.startMenuShortcut, S.chkStartMenu, nullptr, editable,
                    [this] { opt_.startMenuShortcut = !opt_.startMenuShortcut; });
    g.line(panel.x + 16.0f, panel.y + r1 + r2, panel.right() - 16.0f, panel.y + r1 + r2, theme::rule);
    drawCheckboxRow("chk:sdk", {panel.x, panel.y + r1 + r2, panel.w, r3}, opt_.installSdk, S.chkSdk, S.chkSdkSub, editable,
                    [this] { opt_.installSdk = !opt_.installSdk; });
    g.popClip();
    g.strokeRound({panel.x + 0.5f, panel.y + 0.5f, panel.w - 1.0f, panel.h - 1.0f}, theme::radiusCard, theme::rule);

    if (!editable) g.popOpacity();

    if (stage_ == Stage::Error && !errorText_.empty()) {
      RectF errR{x, panel.bottom() + 10.0f, w, 28.0f};
      DrawGlyph(g, Glyph::Warning, errR.x + 8.0f, errR.y + 12.0f, 13.0f, theme::rose);
      g.text(errorText_, {errR.x + 22.0f, errR.y, errR.w - 22.0f, 24.0f}, {12.0f}, theme::rose);
    }
  }

  void paintUninstallerBody(float x, float y, float w, float h) {
    Gfx& g = gfx_;
    const Strings& S = GetStrings(lang_);
    (void)h;

    if (stage_ == Stage::Done) {
      g.fillCircle(x + 22.0f, y + 30.0f, 22.0f, theme::accentSoft);
      DrawGlyph(g, Glyph::CheckCircle, x + 22.0f, y + 30.0f, 24.0f, theme::accent);
      g.text(S.uninstDoneTitle, {x + 58.0f, y + 10.0f, w - 58.0f, 26.0f}, {19.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
      g.text(S.uninstDoneSub, {x + 58.0f, y + 38.0f, w - 58.0f, 20.0f}, {13.0f}, theme::muted);
      return;
    }

    g.text(S.uninstHeading, {x, y, w, 28.0f}, {19.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.textBlock(S.uninstBody, {x, y + 34.0f, w, 44.0f}, {13.5f}, theme::ink2, 20.0f, 2);

    RectF loc{x, y + 92.0f, w, 40.0f};
    g.fillRound(loc, theme::radiusInner, theme::paper2);
    g.strokeRound({loc.x + 0.5f, loc.y + 0.5f, loc.w - 1.0f, loc.h - 1.0f}, theme::radiusInner, theme::rule);
    DrawGlyph(g, Glyph::Folder, loc.x + 18.0f, loc.y + 20.0f, 14.0f, theme::muted);
    g.text(opt_.dir.wstring(), {loc.x + 36.0f, loc.y, loc.w - 48.0f, loc.h}, {12.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink2);
  }

  void paintFooter(float x, float fy, float w, float fh) {
    Gfx& g = gfx_;
    const Strings& S = GetStrings(lang_);

    if (stage_ == Stage::Working) {
      wchar_t pctBuf[16];
      swprintf_s(pctBuf, L"%d%%", std::clamp(progress_, 0, 100));
      g.text(statusText_, {x, fy + 14.0f, w - 54.0f, 20.0f}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink2);
      g.text(pctBuf, {x + w - 50.0f, fy + 14.0f, 50.0f, 20.0f}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true},
             uninstaller_ ? theme::rose : theme::accent, TextAlign::Trailing);
      RectF track{x, fy + 40.0f, w, 7.0f};
      g.fillRound(track, 3.5f, theme::paper3);
      float fw = track.w * (std::clamp(progress_, 0, 100) / 100.0f);
      if (fw > 1.0f) g.fillRound({track.x, track.y, std::max(7.0f, fw), track.h}, 3.5f, uninstaller_ ? theme::rose : theme::accent);
      return;
    }

    const float btnH = 34.0f;
    const float by = fy + (fh - btnH) * 0.5f;
    const wchar_t* primLabel = stage_ == Stage::Done ? (uninstaller_ ? S.btnClose : S.btnFinish)
                               : stage_ == Stage::Error ? S.btnRetry
                               : uninstaller_ ? S.uninstBtn : S.btnInstall;
    float primW = std::max(96.0f, g.measure(primLabel, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 36.0f);
    RectF primR{x + w - primW, by, primW, btnH};
    drawButton("act:primary", primR, primLabel, true, uninstaller_ && stage_ != Stage::Done, true, [this] { startWork(); });

    float leftLimit = primR.x - 12.0f;
    if (stage_ != Stage::Done) {
      float cancelW = std::max(76.0f, g.measure(S.btnCancel, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 28.0f);
      RectF cancelR{primR.x - 10.0f - cancelW, by, cancelW, btnH};
      drawButton("act:cancel", cancelR, S.btnCancel, false, false, true, [this] { DestroyWindow(hwnd_); });
      leftLimit = cancelR.x - 12.0f;
    }

    if (!uninstaller_ && stage_ == Stage::Ready) {
      g.text(S.footerHint, {x, fy, std::max(0.0f, leftLimit - x), fh}, {12.0f}, theme::muted);
    }
  }

  LRESULT handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
      case WM_NCHITTEST: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd_, &pt);
        float x = px2dip(pt.x), y = px2dip(pt.y);
        if (y >= 0.0f && y < theme::headerHeight) {
          if (capClose_.contains(x, y) || capMin_.contains(x, y) || langBtn_.contains(x, y) || langMenuOpen_) return HTCLIENT;
          return HTCAPTION;
        }
        return HTCLIENT;
      }
      case WM_MOUSEMOVE: {
        mouseX_ = px2dip(GET_X_LPARAM(lp));
        mouseY_ = px2dip(GET_Y_LPARAM(lp));
        if (!tracking_) {
          TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, hwnd_, 0};
          tracking_ = TrackMouseEvent(&t) != FALSE;
        }
        const Hit* h = hitAt(mouseX_, mouseY_);
        SetCursor(LoadCursorW(nullptr, (h && h->enabled) ? IDC_HAND : IDC_ARROW));
        invalidate();
        return 0;
      }
      case WM_MOUSELEAVE:
        tracking_ = false;
        mouseX_ = mouseY_ = -1.0f;
        pressedId_.clear();
        invalidate();
        return 0;
      case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) return TRUE;
        break;
      case WM_LBUTTONDOWN: {
        float x = px2dip(GET_X_LPARAM(lp)), y = px2dip(GET_Y_LPARAM(lp));
        mouseX_ = x;
        mouseY_ = y;
        if (langMenuOpen_ && !langMenuRect_.contains(x, y) && !langBtn_.contains(x, y)) {
          langMenuOpen_ = false;
          invalidate();
          return 0;
        }
        if (const Hit* h = hitAt(x, y); h && h->enabled) {
          pressedId_ = h->id;
          SetCapture(hwnd_);
          invalidate();
        }
        return 0;
      }
      case WM_LBUTTONUP: {
        float x = px2dip(GET_X_LPARAM(lp)), y = px2dip(GET_Y_LPARAM(lp));
        if (GetCapture() == hwnd_) ReleaseCapture();
        std::string wasPressed = pressedId_;
        pressedId_.clear();
        if (!wasPressed.empty()) {
          if (const Hit* h = hitAt(x, y); h && h->enabled && h->id == wasPressed && h->act) {
            auto fn = h->act;
            fn();
          }
        }
        invalidate();
        return 0;
      }
      case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
          if (langMenuOpen_) {
            langMenuOpen_ = false;
            invalidate();
          } else if (stage_ != Stage::Working) {
            if (uninstaller_ && stage_ == Stage::Done) ScheduleSelfDeleteIfNeeded(opt_.dir);
            DestroyWindow(hwnd_);
          }
          return 0;
        }
        if (wp == VK_RETURN && !langMenuOpen_ && stage_ != Stage::Working) {
          startWork();
          return 0;
        }
        return 0;
      case WM_WORK_PROGRESS: {
        progress_ = static_cast<int>(wp);
        auto* s = reinterpret_cast<std::wstring*>(lp);
        if (s) {
          statusText_ = *s;
          delete s;
        }
        invalidate();
        return 0;
      }
      case WM_WORK_DONE: {
        bool ok = (wp != 0);
        auto* err = reinterpret_cast<std::wstring*>(lp);
        if (ok) {
          progress_ = 100;
          stage_ = Stage::Done;
        } else {
          stage_ = Stage::Error;
          errorText_ = err ? *err : L"";
        }
        delete err;
        invalidate();
        return 0;
      }
      case WM_SIZE:
        gfx_.resize(LOWORD(lp), HIWORD(lp));
        invalidate();
        return 0;
      case WM_DPICHANGED: {
        gfx_.setDpi(static_cast<float>(HIWORD(wp)));
        auto* r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
      }
      case WM_ERASEBKGND: return 1;
      case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd_, &ps);
        paint();
        EndPaint(hwnd_, &ps);
        return 0;
      }
      case WM_CLOSE:
        if (stage_ == Stage::Working) return 0;
        if (uninstaller_ && stage_ == Stage::Done) ScheduleSelfDeleteIfNeeded(opt_.dir);
        DestroyWindow(hwnd_);
        return 0;
      case WM_DESTROY:
        if (worker_.joinable()) worker_.join();
        gfx_.shutdown();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
  }

  static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    SetupWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
      auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
      self = static_cast<SetupWindow*>(cs->lpCreateParams);
      self->hwnd_ = h;
      SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
      self = reinterpret_cast<SetupWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    }
    return self ? self->handle(msg, wp, lp) : DefWindowProcW(h, msg, wp, lp);
  }

  bool uninstaller_ = false;
  Lang lang_ = Lang::Ko;
  Options opt_;
  HWND hwnd_ = nullptr;
  Gfx gfx_;
  float width_ = 0.0f, height_ = 0.0f;
  float mouseX_ = -1.0f, mouseY_ = -1.0f;
  bool tracking_ = false;
  bool langMenuOpen_ = false;

  RectF capMin_, capClose_, langBtn_, langMenuRect_;
  std::vector<Hit> hits_;
  std::string pressedId_;

  Stage stage_ = Stage::Ready;
  int progress_ = 0;
  std::wstring statusText_;
  std::wstring errorText_;
  std::thread worker_;
};

Options ParseArgs() {
  Options opt;
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv) {
    for (int i = 1; i < argc; ++i) {
      std::wstring a = argv[i];
      if (a == L"--silent" || a == L"/S" || a == L"/silent") opt.silent = true;
      else if (a == L"--uninstall" || a == L"/uninstall") opt.uninstall = true;
      else if (a == L"--no-sdk") opt.installSdk = false;
      else if (a == L"--no-shortcuts") {
        opt.desktopShortcut = false;
        opt.startMenuShortcut = false;
      } else if (a == L"--no-reg") opt.writeRegistry = false;
      else if (a == L"--no-launch") opt.launchAfter = false;
      else if (a.rfind(L"--dir=", 0) == 0) opt.dir = a.substr(6);
    }
    LocalFree(argv);
  }
  return opt;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

  Lang lang = DetectDefaultLang();
  Options opt = ParseArgs();
#ifdef RENNODE_UNINSTALLER_ONLY
  bool uninstallerMode = true;
#else
  bool uninstallerMode = opt.uninstall;
#endif

  if (opt.silent) {
    if (uninstallerMode) {
      fs::path dir = opt.dir.empty() ? fs::path(SelfExePath()).parent_path() : opt.dir;
      opt.dir = dir;
      RunUninstallWork(opt, lang, [](int, const std::wstring&) {});
      ScheduleSelfDeleteIfNeeded(dir);
      CoUninitialize();
      return 0;
    } else {
#ifndef RENNODE_UNINSTALLER_ONLY
      if (opt.dir.empty()) opt.dir = DefaultInstallDir();
      std::wstring err;
      bool ok = RunInstallWork(opt, lang, [](int, const std::wstring&) {}, err);
      CoUninitialize();
      return ok ? 0 : 1;
#else
      CoUninitialize();
      return 1;
#endif
    }
  }

  SetupWindow win(uninstallerMode, lang, std::move(opt));
  if (!win.create(inst)) {
    CoUninitialize();
    return 1;
  }

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  CoUninitialize();
  return 0;
}
