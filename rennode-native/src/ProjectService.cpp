#include "ProjectService.h"

#include <windows.h>
#include <shlobj.h>

#include "Exporter.h"
#include "Project.h"
#include "ProjectDefaults.h"
#include "Sdk.h"
#include "Utf.h"

namespace {
bool FileExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool DirExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring TrimW(const std::wstring& s) {
  size_t a = s.find_first_not_of(L" \t\r\n　");
  if (a == std::wstring::npos) return L"";
  return s.substr(a, s.find_last_not_of(L" \t\r\n　") - a + 1);
}

// A fresh project folder under the projects root (ids are time based; never reuse a folder).
bool MakeProjectDir(const AppPaths& paths, std::string& id, std::wstring& dir, std::wstring& error) {
  SHCreateDirectoryExW(nullptr, paths.projectsRoot.c_str(), nullptr);
  for (int attempt = 0; attempt < 5; ++attempt) {
    id = NewProjectId();
    dir = paths.projectsRoot + L"\\" + Widen(id);
    if (!DirExists(dir) && SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr) == ERROR_SUCCESS) return true;
    Sleep(2);
  }
  error = tx("프로젝트 폴더를 만들지 못했습니다: {0}", {paths.projectsRoot});
  return false;
}

bool Save(const std::wstring& dir, Json& project, std::wstring& error) {
  project.set("updatedAt", Json::String(NowIso()));
  if (WriteProjectFile(dir, project)) return true;
  error = tx("저장하지 못했습니다. 디스크 공간과 폴더 권한을 확인하세요.");
  return false;
}

std::string SdkPathOf(const RenpySdkInfo& sdk) { return sdk.found ? Narrow(sdk.sdkPath) : ""; }
}  // namespace

std::string NewProjectId() { return "proj_" + Base36Now(); }

void EnsureGuiAssets(const AppPaths& paths, const std::wstring& projectDir) {
  if (FileExists(projectDir + L"\\assets\\gui\\textbox.png")) return;
  RenpySdkInfo sdk = CurrentSdk(paths);
  if (!sdk.found) return;
  CopyDirRecursive(sdk.sdkPath + L"\\tutorial\\game\\gui", projectDir + L"\\assets\\gui", nullptr, true);
}

std::string PickActiveScript(const Json& project) {
  for (const Json& n : project["nodes"].items())
    if (n["type"].str() == "start" && n["data"]["isEntry"].asBool() && !n["scriptId"].str().empty()) return n["scriptId"].str();
  const Json& scripts = project["scripts"];
  return scripts.size() ? scripts[size_t(0)]["id"].str() : "";
}

bool CreateProject(const AppPaths& paths, const std::wstring& nameIn, bool tutorial, ImportReport& out, std::wstring& error) {
  std::wstring name = TrimW(nameIn);
  if (name.empty()) name = tutorial ? tx("튜토리얼") : tx("새 비주얼 노벨");
  RenpySdkInfo sdk = CurrentSdk(paths);
  if (tutorial && !sdk.found) {
    error = tx("튜토리얼 프로젝트는 Ren'Py SDK의 튜토리얼 파일로 만듭니다. [앱 설정 → Ren'Py SDK]에서 SDK를 먼저 설치하거나 연결하세요.");
    return false;
  }
  std::string id;
  std::wstring dir;
  if (!MakeProjectDir(paths, id, dir, error)) return false;
  Json project;
  if (tutorial) {
    CopyTutorialAssets(sdk.sdkPath, dir);
    project = CreateStudioTutorialProject(id, Narrow(name), SdkPathOf(sdk), NowIso());
  } else {
    project = CreateBlankProject(id, Narrow(name), NowIso(), SdkPathOf(sdk));
    for (const wchar_t* sub : {L"characters", L"bg", L"audio", L"video", L"gui", L"fonts"}) SHCreateDirectoryExW(nullptr, (dir + L"\\assets\\" + sub).c_str(), nullptr);
  }
  NormalizeProject(project);
  EnsureGuiAssets(paths, dir);
  if (!Save(dir, project, error)) {
    RemoveTree(dir);
    return false;
  }
  out = {};
  out.chapterCount = project["scripts"].size();
  out.project = std::move(project);
  return true;
}

bool ImportProjectFolder(const AppPaths& paths, const std::wstring& sourceDir, const std::wstring& nameIn, ImportReport& out, std::wstring& error) {
  std::wstring tutorialGame;
  bool isTutorial = IsRenpyTutorialFolder(sourceDir, tutorialGame);
  std::wstring name = TrimW(nameIn);
  if (name.empty()) {
    std::wstring s = sourceDir;
    while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    name = s.substr(s.find_last_of(L"\\/") + 1);
  }
  std::string id;
  std::wstring dir;
  if (!MakeProjectDir(paths, id, dir, error)) return false;
  RenpySdkInfo sdk = CurrentSdk(paths);
  if (!ImportRenpyProjectFolder(sourceDir, id, dir, Narrow(name), SdkPathOf(sdk), NowIso(), out, error)) {
    RemoveTree(dir);
    return false;
  }
  NormalizeProject(out.project);
  if (isTutorial) out.project = ArrangeTutorialProject(out.project, tutorialGame);
  EnsureGuiAssets(paths, dir);
  if (!Save(dir, out.project, error)) {
    RemoveTree(dir);
    return false;
  }
  return true;
}

bool ImportScriptFiles(const Json& project, const std::wstring& projectDir, const std::vector<std::wstring>& files, ImportReport& out, std::wstring& error) {
  if (files.empty()) {
    error = tx("불러올 .rpy 파일을 선택해주세요.");
    return false;
  }
  if (!ImportScriptFilesIntoProject(project, files, Base36Now(), out, error)) return false;
  NormalizeProject(out.project);
  return Save(projectDir, out.project, error);
}

bool DeleteProject(const AppPaths& paths, const std::wstring& projectId, std::wstring& error) {
  if (projectId.empty() || projectId == L"." || projectId == L".." ||
      projectId.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) {
    error = tx("잘못된 프로젝트 경로입니다.");
    return false;
  }
  std::wstring dir = paths.projectsRoot + L"\\" + projectId;
  if (!DirExists(dir)) return true;
  RemoveTree(dir);
  if (DirExists(dir)) {
    error = tx("프로젝트 폴더를 완전히 삭제하지 못했습니다. 다른 프로그램에서 파일을 사용 중인지 확인해주세요.");
    return false;
  }
  return true;
}
