#include <windows.h>
#include <objbase.h>

#include "App.h"
#include "MainWindow.h"
#include "Media.h"
#include "Sdk.h"
#include "SdkInstaller.h"

namespace {
// Headless installer hook invoked by the NSIS installer when the user opts to install Ren'Py SDK.
int RunHeadlessSdkInstall(const AppPaths& paths) {
  std::vector<RenpyRelease> releases;
  std::wstring err;
  if (!ListSupportedReleases(releases, err) || releases.empty()) return 1;
  std::wstring sdkPath;
  std::vector<std::string> missing;
  if (!InstallRelease(releases[0], paths.sdkInstallRoot, [](const SdkInstallProgress&) {}, sdkPath, missing, err))
    return 1;
  LinkSdk(paths, sdkPath);
  return 0;
}
}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  int exitCode = 0;
  {
    AppPaths paths = ResolvePaths();
    LoadLanguage(paths, ReadConfig(paths));

    if (cmdLine && wcsstr(cmdLine, L"--install-renpy-sdk")) {
      exitCode = RunHeadlessSdkInstall(paths);
    } else {
      MediaRuntime media;
      MainWindow window;
      if (!window.create(inst, paths)) {
        MessageBoxW(nullptr, L"RenNode Studio could not start (Direct2D unavailable).", L"RenNode Studio", MB_ICONERROR);
        exitCode = 1;
      } else {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
          TranslateMessage(&msg);
          DispatchMessageW(&msg);
        }
        exitCode = static_cast<int>(msg.wParam);
      }
    }
  }
  CoUninitialize();
  return exitCode;
}
