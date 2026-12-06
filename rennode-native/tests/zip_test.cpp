// ZIP reader/inflate against archives made by Windows' own Compress-Archive (deflate), and the writer's
// archives read back. Works in a temporary folder only.
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "../src/Exporter.h"
#include "../src/Sdk.h"
#include "../src/Utf.h"
#include "../src/Zip.h"

namespace {
int g_fail = 0;
void Check(bool ok, const char* what) {
  if (!ok) {
    ++g_fail;
    std::printf("FAIL %s\n", what);
  }
}
void WriteBytes(const std::wstring& path, const std::vector<uint8_t>& data) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  DWORD n = 0;
  if (!data.empty()) WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &n, nullptr);
  CloseHandle(f);
}
std::vector<uint8_t> ReadBytes(const std::wstring& path) {
  std::string s;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  LARGE_INTEGER sz{};
  GetFileSizeEx(f, &sz);
  std::vector<uint8_t> out(static_cast<size_t>(sz.QuadPart));
  DWORD n = 0;
  if (!out.empty()) ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &n, nullptr);
  CloseHandle(f);
  return out;
}
}  // namespace

int wmain() {
  wchar_t tmp[MAX_PATH];
  GetTempPathW(MAX_PATH, tmp);
  std::wstring root = std::wstring(tmp) + L"rennode_zip_test_" + std::to_wstring(GetCurrentProcessId());
  std::wstring src = root + L"\\src";
  SHCreateDirectoryExW(nullptr, (src + L"\\web\\sub 폴더").c_str(), nullptr);

  // Contents that exercise stored, fixed and dynamic deflate blocks and long back-references.
  std::mt19937 rng(12345);
  std::vector<std::pair<std::wstring, std::vector<uint8_t>>> files;
  {
    std::vector<uint8_t> random(3 * 1024 * 1024);
    for (auto& b : random) b = static_cast<uint8_t>(rng());
    files.push_back({L"web\\random.bin", random});
    std::string text;
    for (int i = 0; i < 200000; ++i) text += "label chapter_" + std::to_string(i % 97) + ":\n    e \"안녕하세요 Ren'Py\"\n";
    files.push_back({L"web\\script.rpy", std::vector<uint8_t>(text.begin(), text.end())});
    files.push_back({L"web\\empty.txt", {}});
    files.push_back({L"web\\sub 폴더\\한글 이름.txt", std::vector<uint8_t>{'o', 'k'}});
    std::vector<uint8_t> runs(500000);
    for (size_t i = 0; i < runs.size(); ++i) runs[i] = static_cast<uint8_t>((i / 1000) % 3);
    files.push_back({L"web\\runs.dat", runs});
  }
  for (const auto& f : files) WriteBytes(src + L"\\" + f.first, f.second);

  // Compress-Archive (System.IO.Compression, deflate) — the kind of archive the SDK downloads are.
  std::wstring zipPath = root + L"\\made.zip";
  ProcessResult r = RunProcess(L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe",
                               {L"-NoProfile", L"-Command", L"Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::CreateFromDirectory('" + src + L"\\web', '" +
                                                                    zipPath + L"', [IO.Compression.CompressionLevel]::Optimal, $true)"},
                               root);
  Check(r.code == 0, "Compress-Archive ran");
  ZipReader zip;
  Check(zip.open(zipPath), "open Compress-Archive zip");
  int matched = 0;
  for (const auto& f : files) {
    std::string name = Narrow(f.first);
    for (char& c : name)
      if (c == '\\') c = '/';
    bool found = false;
    for (const auto& e : zip.entries())
      if (e.name == name) {
        found = true;
        std::vector<uint8_t> data;
        bool ok = zip.read(e, data) && data == f.second;
        if (!ok) std::printf("FAIL entry %s (method %u)\n", name.c_str(), e.method);
        else ++matched;
        if (!ok) ++g_fail;
      }
    if (!found) {
      ++g_fail;
      std::printf("FAIL missing entry %s\n", name.c_str());
    }
  }

  // Writer → reader round trip.
  ZipWriter w;
  w.add("preset.json", std::string("{\"name\":\"테스트\"}"));
  w.add("images/img_1.png", files[0].second);
  std::wstring outZip = root + L"\\written.zip";
  Check(w.save(outZip), "writer saves");
  ZipReader back;
  Check(back.open(outZip) && back.entries().size() == 2, "writer output reopens");
  std::vector<uint8_t> data;
  Check(back.entries().size() == 2 && back.read(back.entries()[1], data) && data == files[0].second, "stored entry round trip");

  // Windows' own zip folder can list the writer's archive (sanity check of the format).
  ProcessResult list = RunProcess(L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe",
                                  {L"-NoProfile", L"-Command", L"Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::ExtractToDirectory('" + outZip + L"', '" + root +
                                                                       L"\\expanded')"},
                                  root);
  if (list.code != 0 || ReadBytes(root + L"\\expanded\\images\\img_1.png") != files[0].second)
    std::printf("Expand-Archive (%d): %zu bytes read, %s %s\n", list.code, ReadBytes(root + L"\\expanded\\images\\img_1.png").size(), list.stdoutText.c_str(),
                list.stderrText.c_str());
  Check(list.code == 0 && ReadBytes(root + L"\\expanded\\images\\img_1.png") == files[0].second, "Expand-Archive reads the writer's zip");

  RemoveTree(root);
  std::printf("zip entries %d, failures %d\n", matched, g_fail);
  return g_fail ? 1 : 0;
}
