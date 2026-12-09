#pragma once
#include <string>
#include <vector>

#include "Json.h"
#include "Sdk.h"

// Writes a complete, runnable Ren'Py project to <project>/exported/renpy-game
// (rennode-studio/core/renpyExporter.ts exportRenpyProjectFolder). The game folder is rebuilt from
// scratch each time (saves are kept) so renamed or deleted chapter files never leave stale labels.
struct ExportResult {
  std::wstring exportDir, gameDir;
  std::vector<std::wstring> filesWritten;
};
bool ExportRenpyProjectFolder(const Json& project, const std::wstring& projectDir, const RenpySdkInfo& sdk, ExportResult& out, std::wstring& error,
                              bool paidLicense = false);

// ---- file helpers (core/fsUtils.ts)
using SkipFn = bool (*)(const std::wstring& rel, bool isDir);
void CopyDirRecursive(const std::wstring& src, const std::wstring& dest, bool (*skip)(const std::wstring&, bool) = nullptr, bool keepExisting = false,
                      const std::wstring& rel = L"");
std::vector<std::wstring> ListFilesRecursive(const std::wstring& dir, const std::wstring& rel = L"");  // forward-slash relative paths
void EmptyDirExcept(const std::wstring& dir, const std::vector<std::wstring>& keep);
void RemoveTree(const std::wstring& path);
