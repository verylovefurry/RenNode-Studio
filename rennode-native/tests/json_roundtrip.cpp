// Round-trip test: every project.json (written by JSON.stringify(project, null, 2)) must come back
// byte-identical from Json::Parse + Dump(2). Usage: json_roundtrip.exe <projectsRoot>
#include <windows.h>

#include <cstdio>
#include <string>

#include "../src/Json.h"
#include "../src/Utf.h"

static int g_fail = 0;

static void CheckNumber(double v, const char* expected) {
  std::string got = FormatJsNumber(v);
  if (got != expected) {
    printf("number %.17g: got %s, expected %s\n", v, got.c_str(), expected);
    ++g_fail;
  }
}

int wmain(int argc, wchar_t** argv) {
  // Expected strings are what JavaScript's String(n) prints.
  CheckNumber(0.1, "0.1");
  CheckNumber(1.5, "1.5");
  CheckNumber(-0.0, "0");
  CheckNumber(100, "100");
  CheckNumber(1e21, "1e+21");
  CheckNumber(123456789012345680000.0, "123456789012345680000");
  CheckNumber(0.000001, "0.000001");
  CheckNumber(0.0000001, "1e-7");
  CheckNumber(0.1 + 0.2, "0.30000000000000004");
  CheckNumber(1.2e-10, "1.2e-10");
  CheckNumber(0.4235, "0.4235");

  if (argc < 2) return g_fail ? 1 : 0;
  std::wstring root = argv[1];
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
  int checked = 0;
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
      std::wstring file = root + L"\\" + fd.cFileName + L"\\project.json";
      std::string text;
      if (!ReadFileUtf8(file, text)) continue;
      Json j;
      size_t at = 0;
      if (!Json::Parse(text, j, &at)) {
        printf("%ls: parse error at %zu\n", fd.cFileName, at);
        ++g_fail;
        continue;
      }
      std::string out = j.Dump(2);
      ++checked;
      if (out != text) {
        size_t i = 0;
        while (i < out.size() && i < text.size() && out[i] == text[i]) ++i;
        printf("%ls: differs at byte %zu (sizes %zu vs %zu)\n  orig: %.60s\n  ours: %.60s\n", fd.cFileName, i, text.size(), out.size(), text.c_str() + (i > 20 ? i - 20 : 0), out.c_str() + (i > 20 ? i - 20 : 0));
        ++g_fail;
      } else {
        printf("%ls: identical (%zu bytes)\n", fd.cFileName, text.size());
      }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  printf("checked %d projects, %d failures\n", checked, g_fail);
  return g_fail ? 1 : 0;
}
