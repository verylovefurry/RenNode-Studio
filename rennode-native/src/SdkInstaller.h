#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Installs official Ren'Py SDKs (rennode-studio/core/renpySdkInstaller.ts): lists GitHub releases
// (renpy/renpy), downloads the Windows SDK archive, checks it against the release's published SHA-256
// list, extracts it silently and verifies the extracted version; web/Android build support zips of the
// same release are installed with it.

struct RenpyRelease {
  std::string version, tag, name, publishedAt;
  std::string sdkAssetName, sdkUrl, checksumsUrl;
  uint64_t sdkSize = 0, webSize = 0, raptSize = 0;
};

struct SdkInstallProgress {
  std::string phase;  // download, verify, extract, done
  std::string item;   // sdk, web, rapt
  double ratio = -1;  // 0..1 when known
  uint64_t received = 0, total = 0;
};
using InstallProgressFn = std::function<void(const SdkInstallProgress&)>;

// Published, non-prerelease Windows SDKs in the supported version range, newest first.
bool ListSupportedReleases(std::vector<RenpyRelease>& out, std::wstring& error);

// Each returns false with `error` (a user-facing message) on failure.
bool InstallSdkAddon(const std::wstring& sdkPath, const std::string& addon, const InstallProgressFn& progress, const RenpyRelease* known, std::wstring& error);
bool InstallRelease(const RenpyRelease& release, const std::wstring& installRoot, const InstallProgressFn& progress, std::wstring& sdkPathOut,
                    std::vector<std::string>& missingAddons, std::wstring& error);
bool InstallFromArchive(const std::wstring& exe, const std::wstring& installRoot, const InstallProgressFn& progress, std::wstring& sdkPathOut,
                        bool& verified, std::vector<std::string>& missingAddons, std::wstring& error);

// Version recorded in an SDK folder (renpy/vc_version.py), or "" when it is not an SDK.
std::string SdkFolderVersion(const std::wstring& dir);
std::wstring SdkItemLabel(const std::string& item);  // 웹 빌드 도구 / 안드로이드 빌드 도구 / Ren'Py SDK
