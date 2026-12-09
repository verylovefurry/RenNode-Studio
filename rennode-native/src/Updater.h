#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "App.h"

// GitHub Releases auto-update checker & downloader (zero third-party deps; WinHTTP via Net.h).
inline constexpr const char* kAppVersion = "1.1.2";
inline constexpr const char* kGithubOwner = "verylovefurry";
inline constexpr const char* kGithubRepo = "RenNode-Studio";
inline constexpr const wchar_t* kGithubLatestApiUrl =
    L"https://api.github.com/repos/verylovefurry/RenNode-Studio/releases/latest";
inline constexpr const wchar_t* kGithubReleasesPageUrl =
    L"https://github.com/verylovefurry/RenNode-Studio/releases";

struct UpdateReleaseInfo {
  std::string tag;          // e.g. "v1.0.1"
  std::string version;      // normalized, e.g. "1.0.1"
  std::string title;        // release name
  std::string notes;        // release body
  std::string htmlUrl;      // release web page
  std::string assetName;    // preferred installer filename (e.g. RenNodeStudio-Setup-1.0.1.exe)
  std::string downloadUrl;  // browser_download_url
  uint64_t assetSize = 0;
};

// Strips leading 'v'/'V' and pre-release suffix, returning "major.minor.patch".
std::string NormalizeVersion(const std::string& raw);

// Returns -1 if a < b, 0 if a == b, +1 if a > b.
int CompareSemVer(const std::string& a, const std::string& b);

// Parses the JSON response from GitHub's `/releases/latest` endpoint.
bool ParseGithubReleaseJson(const std::string& body, UpdateReleaseInfo& out, std::wstring& error);

// Queries GitHub Releases API for the latest published release.
bool CheckGithubLatestRelease(UpdateReleaseInfo& out, std::wstring& error);

// Reads/writes `"update": { "autoCheckDisabled": bool }` in studio-config.json.
// When disabled ("이 버전 유지"), startup update checks stay silent even across new releases
// until the user updates manually or re-enables auto-check in App Settings.
bool IsAutoUpdateCheckDisabled(const AppPaths& paths);
void SetAutoUpdateCheckDisabled(const AppPaths& paths, bool disabled);

// True when `info.version > kAppVersion` and auto-check is not disabled.
bool ShouldPromptForRelease(const AppPaths& paths, const UpdateReleaseInfo& info);

// Downloads `info.downloadUrl` into `%TEMP%\RenNodeStudio-Update\<assetName>`.
bool DownloadUpdateInstaller(const UpdateReleaseInfo& info,
                             const std::function<void(uint64_t received, uint64_t total)>& progress,
                             std::wstring& downloadedPath, std::wstring& error);
