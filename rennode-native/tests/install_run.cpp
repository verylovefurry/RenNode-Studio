// Installs the newest supported Ren'Py release into a folder without linking it anywhere:
//   install_run.exe <installRoot>
// Exercises the real path: GitHub release list, download, official SHA-256, self-extracting archive,
// version check, and the web/Android zips extracted with the app's own inflate.
#include <windows.h>

#include <cstdio>

#include "../src/Sdk.h"
#include "../src/SdkInstaller.h"
#include "../src/Utf.h"

int wmain(int argc, wchar_t** argv) {
  if (argc < 2) return 2;
  std::vector<RenpyRelease> releases;
  std::wstring err;
  if (!ListSupportedReleases(releases, err) || releases.empty()) {
    std::printf("releases: %s\n", Narrow(err).c_str());
    return 1;
  }
  const RenpyRelease& r = releases[0];
  std::printf("release %s (%s) sdk %llu web %llu rapt %llu bytes, %zu supported releases\n", r.name.c_str(), r.tag.c_str(), r.sdkSize, r.webSize, r.raptSize,
              releases.size());
  std::string lastPhase;
  auto progress = [&](const SdkInstallProgress& p) {
    std::string key = p.item + ":" + p.phase;
    if (key != lastPhase) {
      std::printf("  %s %s\n", p.item.c_str(), p.phase.c_str());
      lastPhase = key;
    }
  };
  std::wstring sdkPath;
  std::vector<std::string> missing;
  DWORD t0 = GetTickCount();
  if (!InstallRelease(r, argv[1], progress, sdkPath, missing, err)) {
    std::printf("install failed: %s\n", Narrow(err).c_str());
    return 1;
  }
  RenpySdkInfo info = DetectRenpySdk(sdkPath, L"", L"");
  std::printf("installed %s in %lus: found=%d version=%s web=%d rapt=%d missing=%zu\n", Narrow(sdkPath).c_str(), (GetTickCount() - t0) / 1000, info.found,
              info.version.c_str(), info.hasWebDlc, info.hasAndroidDlc, missing.size());
  return info.found && info.hasWebDlc && info.hasAndroidDlc ? 0 : 1;
}
