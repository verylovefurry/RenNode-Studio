// Runs the native exporter on a project folder: export_run.exe <projectDir> <sdkDir>
// Used with tests/golden/export_run.mts (the TypeScript exporter) to compare both exports file by file.
#include <windows.h>

#include <cstdio>

#include "../src/Exporter.h"
#include "../src/ProjectDefaults.h"
#include "../src/Utf.h"

int wmain(int argc, wchar_t** argv) {
  if (argc < 3) {
    std::printf("usage: export_run <projectDir> <sdkDir>\n");
    return 2;
  }
  std::string text;
  Json project;
  if (!ReadFileUtf8(std::wstring(argv[1]) + L"\\project.json", text) || !Json::Parse(text, project)) {
    std::printf("cannot read project.json\n");
    return 1;
  }
  NormalizeProject(project);  // the app exports the project as loaded (normalized)
  RenpySdkInfo sdk = DetectRenpySdk(argv[2], L"", L"");
  if (!sdk.found) {
    std::printf("SDK not found\n");
    return 1;
  }
  ExportResult r;
  std::wstring err;
  if (!ExportRenpyProjectFolder(project, argv[1], sdk, r, err)) {
    std::printf("export failed: %s\n", Narrow(err).c_str());
    return 1;
  }
  std::printf("exported %zu items\n", r.filesWritten.size());
  return 0;
}
