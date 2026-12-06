// Runs the native importer on the inputs listed in tests/golden/import/*.json (made by gen_import.mts)
// and compares with the TypeScript results. Usage: import_golden.exe <goldenDir> <sdkDir>
#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "../src/Exporter.h"
#include "../src/Importer.h"
#include "../src/Json.h"
#include "../src/Utf.h"

static int g_fail = 0, g_checks = 0;
static const char* kNow = "2026-01-01T00:00:00.000Z";

static void Compare(const std::string& name, const char* what, const std::string& expected, const std::string& actual) {
  ++g_checks;
  if (expected == actual) return;
  ++g_fail;
  size_t i = 0;
  while (i < expected.size() && i < actual.size() && expected[i] == actual[i]) ++i;
  int line = 1;
  for (size_t k = 0; k < i; ++k)
    if (expected[k] == '\n') ++line;
  auto lineAt = [](const std::string& s, size_t at) {
    size_t a = s.rfind('\n', at == 0 ? 0 : at - 1);
    a = (a == std::string::npos) ? 0 : a + 1;
    size_t b = s.find('\n', at);
    return s.substr(a, (b == std::string::npos ? s.size() : b) - a);
  };
  printf("DIFF %s %s line %d\n  ts : %s\n  c++: %s\n", name.c_str(), what, line, lineAt(expected, i).c_str(), lineAt(actual, i).c_str());
}

static Json Strings(const std::vector<std::string>& v) {
  Json a = Json::Array();
  for (const auto& s : v) a.push(Json::String(s));
  return a;
}

static void ListRel(const std::wstring& dir, const std::string& rel, std::vector<std::string>& out) {
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    std::wstring n = fd.cFileName;
    if (n == L"." || n == L"..") continue;
    std::string r = rel.empty() ? Narrow(n) : rel + "/" + Narrow(n);
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ListRel(dir + L"\\" + n, r, out);
    else out.push_back(r);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
}

static bool Load(const std::wstring& file, Json& out) {
  std::string text;
  return ReadFileUtf8(file, text) && Json::Parse(text, out);
}

int wmain(int argc, wchar_t** argv) {
  if (argc < 3) {
    printf("usage: import_golden <goldenDir> <sdkDir>\n");
    return 2;
  }
  std::wstring golden = std::wstring(argv[1]) + L"\\import\\", sdk = argv[2];
  wchar_t tmpBuf[MAX_PATH];
  GetTempPathW(MAX_PATH, tmpBuf);
  std::wstring tmp = std::wstring(tmpBuf) + L"rn-import-native-" + std::to_wstring(GetCurrentProcessId());
  CreateDirectoryW(tmp.c_str(), nullptr);

  // 1. whole folders
  for (const wchar_t* name : {L"tutorial", L"the_question"}) {
    Json g;
    std::string label = "folder_" + Narrow(name);
    if (!Load(golden + L"folder_" + name + L".json", g)) {
      printf("missing %s\n", label.c_str());
      ++g_fail;
      continue;
    }
    std::wstring projectDir = tmp + L"\\" + name;
    CreateDirectoryW(projectDir.c_str(), nullptr);
    ImportReport r;
    std::wstring err;
    if (!ImportRenpyProjectFolder(sdk + L"\\" + Widen(g["source"].str()), g["projectId"].str(), projectDir, g["name"].str(), Narrow(sdk), kNow, r, err)) {
      printf("FAIL %s: %ls\n", label.c_str(), err.c_str());
      ++g_fail;
      continue;
    }
    Json project = r.project;
    int linked = -1;
    if (g["tutorial"].asBool()) project = ArrangeTutorialProject(project, sdk + L"\\" + Widen(g["source"].str()) + L"\\game", &linked);
    Compare(label, "project", g["project"].Dump(2), project.Dump(2));
    Compare(label, "warnings", g["warnings"].Dump(2), Strings(r.warnings).Dump(2));
    Compare(label, "counts", std::to_string(g["chapterCount"].asNumber()) + "/" + std::to_string(g["codeNodeCount"].asNumber()) + "/" + std::to_string(g["linked"].asNumber()),
            std::to_string(double(r.chapterCount)) + "/" + std::to_string(double(r.codeNodeCount)) + "/" + std::to_string(double(linked)));
    std::vector<std::string> copied;
    ListRel(projectDir + L"\\game", "", copied);
    std::sort(copied.begin(), copied.end());
    Compare(label, "copied", g["copied"].Dump(2), Strings(copied).Dump(2));
  }

  // 2. chapter files
  {
    Json g;
    if (Load(golden + L"files.json", g)) {
      std::vector<std::wstring> sources;
      for (const Json& s : g["sources"].items()) {
        std::wstring p = sdk + L"\\" + Widen(s.str());
        std::replace(p.begin(), p.end(), L'/', L'\\');
        sources.push_back(p);
      }
      ImportReport r;
      std::wstring err;
      if (!ImportScriptFilesIntoProject(g["base"], sources, g["stamp"].str(), r, err)) {
        printf("FAIL files: %ls\n", err.c_str());
        ++g_fail;
      } else {
        Compare("files", "project", g["project"].Dump(2), r.project.Dump(2));
        Compare("files", "warnings", g["warnings"].Dump(2), Strings(r.warnings).Dump(2));
        Compare("files", "counts", std::to_string(g["chapterCount"].asNumber()) + "/" + std::to_string(g["codeNodeCount"].asNumber()),
                std::to_string(double(r.chapterCount)) + "/" + std::to_string(double(r.codeNodeCount)));
      }
    } else {
      printf("missing files.json\n");
      ++g_fail;
    }
  }

  // 3. studio tutorial
  {
    Json g;
    if (Load(golden + L"studio_tutorial.json", g))
      Compare("studio_tutorial", "project", g["project"].Dump(2), CreateStudioTutorialProject(g["id"].str(), g["name"].str(), Narrow(sdk), kNow).Dump(2));
    else {
      printf("missing studio_tutorial.json\n");
      ++g_fail;
    }
  }

  // 4. refused input
  {
    Json g;
    if (Load(golden + L"blocked.json", g)) {
      for (const Json& f : g["folders"].items()) {
        std::wstring root = tmp + L"\\blocked\\" + Widen(f["name"].str());
        for (const auto& m : f["files"].members()) {
          std::wstring file = root + L"\\" + Widen(m.first);
          std::replace(file.begin(), file.end(), L'/', L'\\');
          SHCreateDirectoryExW(nullptr, file.substr(0, file.find_last_of(L'\\')).c_str(), nullptr);
          WriteFileUtf8(file, m.second.str());
        }
        std::wstring out = tmp + L"\\blocked-out\\" + Widen(f["name"].str());
        SHCreateDirectoryExW(nullptr, out.c_str(), nullptr);
        std::wstring err;
        AssertImportableFolder(root, err);
        Compare("blocked " + f["name"].str(), "assert", f["assert"].str(), Narrow(err));
        err.clear();
        ImportReport r;
        ImportRenpyProjectFolder(root, "p", out, f["name"].str(), "", kNow, r, err);
        Compare("blocked " + f["name"].str(), "import", f["import"].str(), Narrow(err));
      }
      for (const Json& s : g["scripts"].items()) {
        std::wstring err;
        AssertImportableScript(Widen(s["label"].str()), s["content"].str(), err);
        Compare("script " + s["label"].str(), "error", s["error"].str(), Narrow(err));
      }
    } else {
      printf("missing blocked.json\n");
      ++g_fail;
    }
  }

  RemoveTree(tmp);
  printf("import golden: %d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
