// Compiles every tests/golden/out/<case>/normalized.json with the C++ compiler and compares each output
// with what the TypeScript compiler produced (tests/golden/gen.mts). Usage: compile_golden.exe <goldenDir>
#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

#include "../src/Json.h"
#include "../src/ProjectDefaults.h"
#include "../src/RenpyCompiler.h"
#include "../src/Utf.h"

static int g_fail = 0, g_files = 0;

static void Compare(const std::wstring& caseName, const std::wstring& file, const std::string& expected, const std::string& actual) {
  ++g_files;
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
  printf("DIFF %ls/%ls line %d (sizes %zu vs %zu)\n  ts : %s\n  c++: %s\n", caseName.c_str(), file.c_str(), line, expected.size(), actual.size(), lineAt(expected, i).c_str(), lineAt(actual, i).c_str());
}

int wmain(int argc, wchar_t** argv) {
  SetConsoleOutputCP(CP_UTF8);
  if (argc < 2) return 2;
  std::wstring root = argv[1];
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return 2;
  int cases = 0;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
    std::wstring dir = root + L"\\" + fd.cFileName;
    std::string text;
    Json project;
    if (!ReadFileUtf8(dir + L"\\normalized.json", text) || !Json::Parse(text, project)) continue;
    ++cases;
    int before = g_fail;

    // normalizeProject: input.json must normalize to exactly normalized.json (and report the same change flag)
    {
      std::string inputText, metaText;
      Json input, meta;
      if (ReadFileUtf8(dir + L"\\input.json", inputText) && Json::Parse(inputText, input)) {
        bool changed = NormalizeProject(input);
        Compare(fd.cFileName, L"normalized.json", text, input.Dump(2));
        ReadFileUtf8(dir + L"\\meta.json", metaText);
        Json::Parse(metaText, meta);
        if (meta["normalizeChanged"].asBool() != changed) {
          printf("DIFF %ls: normalize changed flag %d vs %d\n", fd.cFileName, meta["normalizeChanged"].asBool(), changed);
          ++g_fail;
        }
      }
      // createBlankProject: gen.mts builds gen_blank with fixed id/name/time and then adds createdAt.
      if (std::wstring(fd.cFileName) == L"gen_blank") {
        Json blank = CreateBlankProject("proj_golden_blank", "Golden Blank", "2026-01-01T00:00:00.000Z");
        blank.set("createdAt", Json::String("2026-01-01T00:00:00.000Z"));
        Compare(fd.cFileName, L"input.json (createBlankProject)", inputText, blank.Dump(2));
      }
    }

    CompiledRenpyBundle b = CompileProjectToRenpy(project);

    std::string expected;
    for (const auto& s : b.scriptFiles) {
      std::wstring name = Widen(s.fileName);
      for (auto& c : name)
        if (c == L'/' || c == L'\\') c = L'_';
      std::wstring fname;
      for (size_t k = 0; k < name.size(); ++k) fname += name[k] == L'_' && (Widen(s.fileName)[k] == L'/' || Widen(s.fileName)[k] == L'\\') ? L"__" : std::wstring(1, name[k]);
      expected.clear();
      ReadFileUtf8(dir + L"\\scripts\\" + fname, expected);
      Compare(fd.cFileName, L"scripts/" + fname, expected, s.content);
    }
    expected.clear();
    ReadFileUtf8(dir + L"\\characters.rpy", expected);
    Compare(fd.cFileName, L"characters.rpy", expected, b.charactersRpy);
    expected.clear();
    ReadFileUtf8(dir + L"\\transforms.rpy", expected);
    Compare(fd.cFileName, L"transforms.rpy", expected, b.transformsRpy);
    expected.clear();
    bool hasUi = ReadFileUtf8(dir + L"\\ui.rpy", expected);
    if (hasUi != b.uiPresetsRpy.has_value()) {
      printf("DIFF %ls: studio UI presence differs\n", fd.cFileName);
      ++g_fail;
    } else if (hasUi) {
      Compare(fd.cFileName, L"ui.rpy", expected, *b.uiPresetsRpy);
    }
    expected.clear();
    ReadFileUtf8(dir + L"\\plugins.rpy", expected);
    Compare(fd.cFileName, L"plugins.rpy", expected, b.pluginsRpy);

    // meta: script order, font patch and variable map, rebuilt like gen.mts writes them
    Json meta;
    expected.clear();
    ReadFileUtf8(dir + L"\\meta.json", expected);
    Json::Parse(expected, meta);
    Json mine = Json::Object();
    mine.set("normalizeChanged", meta["normalizeChanged"]);
    Json files = Json::Array();
    for (const auto& s : b.scriptFiles) files.push(Json::String(s.fileName));
    mine.set("scriptFiles", files);
    Json fp = Json::Object();
    if (b.fontPatch.textFont) fp.set("textFont", Json::String(*b.fontPatch.textFont));
    if (b.fontPatch.nameFont) fp.set("nameFont", Json::String(*b.fontPatch.nameFont));
    if (b.fontPatch.interfaceFont) fp.set("interfaceFont", Json::String(*b.fontPatch.interfaceFont));
    mine.set("fontPatch", fp);
    Json vm = Json::Object();
    for (const auto& kv : b.varNameMap) vm.set(kv.first, Json::String(kv.second));
    mine.set("varNameMap", vm);
    Compare(fd.cFileName, L"meta.json", expected, mine.Dump(2));

    printf("%-16ls %s\n", fd.cFileName, g_fail == before ? "identical" : "DIFFERENT");
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  printf("cases %d, files %d, failures %d\n", cases, g_files, g_fail);
  return g_fail ? 1 : 0;
}
