// Parses every input listed in tests/golden/parser/*.json with the C++ parser and compares the result
// (and the characters it created) with what the TypeScript parser produced. Usage: parse_golden.exe <goldenDir>
#include <windows.h>

#include <cstdio>
#include <string>
#include <unordered_set>

#include "../src/Json.h"
#include "../src/RenpyCompiler.h"
#include "../src/RenpyParser.h"
#include "../src/Utf.h"

static int g_fail = 0;

static void Compare(const std::wstring& name, const char* what, const std::string& expected, const std::string& actual) {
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
  printf("DIFF %ls %s line %d\n  ts : %s\n  c++: %s\n", name.c_str(), what, line, lineAt(expected, i).c_str(), lineAt(actual, i).c_str());
}

int wmain(int argc, wchar_t** argv) {
  SetConsoleOutputCP(CP_UTF8);
  if (argc < 2) return 2;
  std::wstring golden = argv[1];
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((golden + L"\\parser\\*.json").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return 2;
  int files = 0, same = 0;
  do {
    std::string text;
    Json g;
    if (!ReadFileUtf8(golden + L"\\parser\\" + fd.cFileName, text) || !Json::Parse(text, g)) continue;
    ++files;
    int before = g_fail;
    std::string projectText, source;
    Json project;
    ReadFileUtf8(golden + L"\\" + Widen(g["project"].str()), projectText);
    Json::Parse(projectText, project);
    std::wstring input = Widen(g["input"].str());
    if (input.find(L':') == std::wstring::npos) input = golden + L"\\" + input;
    ReadFileUtf8(input, source);

    std::string prefix = g.find("stripped") ? "cv_" : "imp_";
    if (g.find("stripped")) {
      std::unordered_set<std::string> idents;
      for (const auto& kv : BuildIdentMaps(project).varIdent) idents.insert(kv.second.rfind("persistent.", 0) == 0 ? kv.second.substr(11) : kv.second);
      source = StripStudioGeneratedLines(source, idents);
      Compare(fd.cFileName, "stripped", g["stripped"].str(), source);
    }
    auto res = CreateProjectResolvers(project, prefix);
    ParseOptions opts;
    opts.scriptId = g["scriptId"].str();
    opts.idPrefix = g.find("stripped") ? "cv_" : "c1_";
    opts.resolvers = &res->resolvers;
    if (g.find("originY")) opts.originY = g["originY"].asNumber();
    ParsedScript parsed = ParseRenpyScript(source, opts);
    Compare(fd.cFileName, "result", g["result"].Dump(2), parsed.toJson().Dump(2));
    Compare(fd.cFileName, "newCharacters", g["newCharacters"].Dump(2), res->newCharacters.Dump(2));
    if (g_fail == before) ++same;
    else printf("  (%ls)\n", fd.cFileName);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  printf("parser files %d, identical %d, failures %d\n", files, same, g_fail);
  return g_fail ? 1 : 0;
}
