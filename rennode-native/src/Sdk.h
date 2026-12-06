#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "App.h"
#include "Json.h"

// The linked Ren'Py SDK (rennode-studio/core/renpySdk.ts + the SDK parts of studioService.ts).

struct RenpySdkInfo {
  bool found = false;
  std::wstring sdkPath;
  std::string version;
  std::wstring problem;  // why a remembered/explicit SDK was rejected
  bool hasWebDlc = false, hasAndroidDlc = false, hasKoreanFont = false, hasTutorialGui = false;
};

// Supported range of the compiler (shared/renpyVersions.ts).
bool IsSupportedRenpyVersion(const std::string& text);
std::wstring SupportedRangeLabel();
std::string ShortVersion(const std::string& text);  // "8.6.1.26111705" → "8.6.1"
std::string SdkVersionAt(const std::wstring& dir);  // renpy/vc_version.py of a folder with renpy.exe, else ""
bool ParseRenpyVersion(const std::string& text, int& major, int& minor, int& patch);

// Search order: explicit path, the remembered path, then (development builds) SDK-looking folders in
// the workspace. Only SDKs in the supported version range count as found.
RenpySdkInfo DetectRenpySdk(const std::wstring& customPath, const std::wstring& rememberedPath, const std::wstring& workspaceRoot);

// App-wide SDK from studio-config.json; a newly found SDK is remembered.
RenpySdkInfo CurrentSdk(const AppPaths& paths);
RenpySdkInfo LinkSdk(const AppPaths& paths, const std::wstring& dir);
void UnlinkSdk(const AppPaths& paths);
void WriteConfig(const AppPaths& paths, const Json& cfg);

// ---- running Ren'Py

struct ProcessResult {
  int code = 0;
  std::string stdoutText, stderrText;
};

// Runs a console program hidden (PYTHONIOENCODING=utf-8) and collects its output; blocks.
ProcessResult RunProcess(const std::wstring& exe, const std::vector<std::wstring>& args, const std::wstring& cwd);
void StartDetached(const std::wstring& exe, const std::vector<std::wstring>& args, const std::wstring& cwd);

ProcessResult RunRenpyLint(const std::wstring& sdkPath, const std::wstring& exportDir);
void LaunchRenpyGame(const std::wstring& sdkPath, const std::wstring& exportDir);
void LaunchRenpyLauncher(const std::wstring& sdkPath);

struct BuildResult {
  bool success = true;
  std::wstring outputDir;
  std::vector<std::string> logs;
  std::vector<std::wstring> artifacts;
};
// platforms: win, mac, linux, pc, market, web, android
BuildResult BuildRenpyPlatforms(const std::wstring& sdkPath, const std::wstring& exportDir, const std::wstring& destDir, const std::vector<std::string>& platforms);

// Runs `work` on a worker thread and hands its result back on the UI thread (through `window`'s
// message queue, kTaskDoneMessage), so long SDK commands never freeze the window.
void RunInBackground(HWND window, std::function<std::function<void()>()> work);
constexpr UINT kTaskDoneMessage = WM_APP + 2;
void FinishBackgroundTask(LPARAM lp);  // call from the window procedure on kTaskDoneMessage
void DrainBackgroundTasks(HWND window);  // call on WM_DESTROY to free queued functors
// Runs `fn` on the UI thread soon (safe to call from any thread).
void PostToUi(HWND window, std::function<void()> fn);
