#include "App.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <unordered_map>

#include "Utf.h"

namespace {
bool DirExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
bool FileExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
std::wstring Parent(const std::wstring& p) {
  size_t i = p.find_last_of(L"\\/");
  return i == std::wstring::npos ? p : p.substr(0, i);
}
std::wstring KnownFolder(REFKNOWNFOLDERID id) {
  PWSTR raw = nullptr;
  std::wstring out;
  if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &raw))) out = raw;
  CoTaskMemFree(raw);
  return out;
}

std::string g_language = "ko";
Json g_table;  // translations for g_language (empty for Korean)
}  // namespace

AppPaths ResolvePaths() {
  AppPaths p;
  wchar_t buf[MAX_PATH * 2];
  DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
  p.exeDir = Parent(std::wstring(buf, n));
  p.localesDir = p.exeDir + L"\\locales";
  p.configDir = KnownFolder(FOLDERID_RoamingAppData) + L"\\rennode-studio";
  p.sdkInstallRoot = KnownFolder(FOLDERID_LocalAppData) + L"\\RenNodeStudio\\renpy-sdk";

  // A command-line override (--projects <dir>) wins; a development build (rennode-native\build\) uses the
  // repository's projects folder like the Electron dev app; an installed app uses Documents.
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  for (int i = 1; argv && i + 1 < argc; ++i)
    if (std::wstring(argv[i]) == L"--projects") p.projectsRoot = argv[i + 1];
  LocalFree(argv);
  // Like the Electron dev app (searchWorkspaceSdk), a development build looks for an SDK next to the repo.
  if (FileExists(Parent(p.exeDir) + L"\\build.bat")) p.workspaceRoot = Parent(Parent(p.exeDir));
  if (p.projectsRoot.empty()) {
    std::wstring repo = Parent(Parent(p.exeDir));
    if (FileExists(Parent(p.exeDir) + L"\\build.bat") && DirExists(repo + L"\\projects")) p.projectsRoot = repo + L"\\projects";
  }
  if (p.projectsRoot.empty()) p.projectsRoot = KnownFolder(FOLDERID_Documents) + L"\\RenNodeStudioProjects";
  CreateDirectoryW(p.projectsRoot.c_str(), nullptr);
  return p;
}

Json ReadConfig(const AppPaths& paths) {
  std::string text;
  Json cfg;
  if (!ReadFileUtf8(paths.configDir + L"\\studio-config.json", text) || !Json::Parse(text, cfg) || !cfg.isObject()) return Json::Object();
  return cfg;
}

// ---- language ----

namespace {
// Same mapping as shared/i18n.ts languageFromLocale.
std::string LanguageFromLocale(std::wstring locale) {
  std::transform(locale.begin(), locale.end(), locale.begin(), ::towlower);
  if (locale.rfind(L"ko", 0) == 0) return "ko";
  if (locale.rfind(L"ja", 0) == 0) return "ja";
  if (locale.rfind(L"zh", 0) == 0) {
    for (const wchar_t* t : {L"hant", L"tw", L"hk", L"mo"})
      if (locale.find(t) != std::wstring::npos) return "zh-Hant";
    return "zh-Hans";
  }
  return "en";
}
bool IsAppLanguage(const std::string& l) { return l == "ko" || l == "en" || l == "ja" || l == "zh-Hans" || l == "zh-Hant"; }
}  // namespace

void LoadLanguage(const AppPaths& paths, const Json& config) {
  std::string lang = config["language"].str();
  if (!IsAppLanguage(lang)) {
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = L"";
    GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH);
    lang = LanguageFromLocale(name);
  }
  g_language = lang;
  g_table = Json::Object();
  if (lang == "ko") return;
  std::string text;
  if (ReadFileUtf8(paths.localesDir + L"\\" + Widen(lang) + L".json", text)) Json::Parse(text, g_table);
}

const std::string& CurrentLanguage() { return g_language; }

std::wstring tx(std::string_view ko, const std::vector<std::wstring>& args) {
  const Json& hit = g_table[ko];
  std::wstring s = Widen(hit.isString() ? std::string_view(hit.asString()) : ko);
  for (size_t i = 0; i < args.size(); ++i) {
    std::wstring key = L"{" + std::to_wstring(i) + L"}";
    for (size_t at = s.find(key); at != std::wstring::npos; at = s.find(key, at + args[i].size())) s.replace(at, key.size(), args[i]);
  }
  return s;
}

std::string TrU8(std::string_view ko) {
  const Json& hit = g_table[ko];
  return hit.isString() ? hit.asString() : std::string(ko);
}

// ---- projects ----

std::vector<ProjectSummary> ListProjects(const std::wstring& root) {
  std::vector<ProjectSummary> list;
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return list;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
    std::string text;
    Json p;
    if (!ReadFileUtf8(root + L"\\" + fd.cFileName + L"\\project.json", text) || !Json::Parse(text, p) || !p.isObject()) continue;
    ProjectSummary s;
    s.id = fd.cFileName;
    s.name = Widen(p["name"].str());
    s.updatedAt = p["updatedAt"].str();
    s.scriptCount = p["scripts"].size();
    s.nodeCount = p["nodes"].size();
    s.characterCount = p["characters"].size();
    list.push_back(std::move(s));
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  std::sort(list.begin(), list.end(), [](const ProjectSummary& a, const ProjectSummary& b) { return a.updatedAt > b.updatedAt; });
  return list;
}
