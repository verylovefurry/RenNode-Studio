#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "Json.h"

// ---- Paths and app settings ------------------------------------------------------------------

struct AppPaths {
  std::wstring exeDir;        // folder of RenNodeStudio.exe
  std::wstring configDir;     // %APPDATA%\rennode-studio (shared with the Electron app)
  std::wstring projectsRoot;  // dev tree: <repo>\projects, installed: Documents\RenNodeStudioProjects
  std::wstring localesDir;    // <exeDir>\locales
  std::wstring workspaceRoot; // development builds only: the repository root (searched for an SDK)
  std::wstring sdkInstallRoot;  // %LOCALAPPDATA%/RenNodeStudio/renpy-sdk (same folder as the Electron app)
};

AppPaths ResolvePaths();
// studio-config.json (sdkPath, sdkUnlinked, language, ui); an empty object when missing or unreadable.
Json ReadConfig(const AppPaths& paths);

// ---- UI language (Korean source text is the key, like the Electron app's tx()) -----------------

void LoadLanguage(const AppPaths& paths, const Json& config);
const std::string& CurrentLanguage();
// Translates Korean source text and fills {0}, {1}, … with args.
std::wstring tx(std::string_view ko, const std::vector<std::wstring>& args = {});
// UTF-8 form of tx for generated text (compiled .rpy strings).
std::string TrU8(std::string_view ko);

// ---- Projects -------------------------------------------------------------------------------

struct ProjectSummary {
  std::wstring id;
  std::wstring name;
  std::string updatedAt;  // ISO time from project.json
  size_t scriptCount = 0;
  size_t nodeCount = 0;
  size_t characterCount = 0;
};

// Projects under the root, most recently updated first. Folders without a readable project.json are skipped.
std::vector<ProjectSummary> ListProjects(const std::wstring& projectsRoot);
