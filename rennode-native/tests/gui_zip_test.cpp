// GUI preset packs: export a preset with an image, import it back into the same project, and check the
// image is extracted under assets/gui/packs/<new id>/ with the preset's path rewritten. Also checks that
// archives without preset.json and image entries outside images/ are refused. Temporary folder only.
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <string>

#include "../src/GuiPresetZip.h"
#include "../src/ProjectDefaults.h"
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
std::wstring TempDir() {
  wchar_t base[MAX_PATH];
  GetTempPathW(MAX_PATH, base);
  std::wstring dir = std::wstring(base) + L"rn_gui_zip_" + std::to_wstring(GetCurrentProcessId());
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}
void RemoveTree(const std::wstring& dir) {
  std::wstring from = dir + L'\0';
  SHFILEOPSTRUCTW op{};
  op.wFunc = FO_DELETE;
  op.pFrom = from.c_str();
  op.fFlags = FOF_NO_UI;
  SHFileOperationW(&op);
}
}  // namespace

int main() {
  std::wstring root = TempDir();
  std::wstring proj = root + L"\\proj";
  CreateDirectoryW(proj.c_str(), nullptr);
  CreateDirectoryW((proj + L"\\assets").c_str(), nullptr);
  CreateDirectoryW((proj + L"\\assets\\gui").c_str(), nullptr);
  const std::string png = "\x89PNG\r\n\x1a\nfake-image-bytes";
  WriteFileUtf8(proj + L"\\assets\\gui\\logo.png", png);

  Json project = Json::Object();
  Json presets = Json::Array();
  Json preset = CreateDefaultGuiPreset();
  preset.set("id", Json::String("preset_a"));
  preset.set("name", Json::String("Pack"));
  Json title = preset["title"];
  title.set("logoImagePath", Json::String("assets/gui/logo.png"));
  preset.set("title", title);
  presets.push(preset);
  project.set("uiPresets", presets);
  NormalizeProject(project);

  // export
  std::wstring zipPath = root + L"\\pack.zip";
  std::wstring err;
  Check(ExportGuiPresetZip(proj, project["uiPresets"][0], zipPath, err), "export");
  ZipReader zr;
  Check(zr.open(zipPath), "open exported zip");
  bool hasJson = false, hasImage = false, hasReadme = false;
  for (const auto& e : zr.entries()) {
    hasJson |= e.name == "preset.json";
    hasReadme |= e.name == "README.txt";
    hasImage |= e.name.rfind("images/img_", 0) == 0;
  }
  Check(hasJson && hasImage && hasReadme, "zip entries");

  // import
  Json added;
  Check(ImportGuiPresetZip(project, proj, zipPath, added, err), "import");
  Check(project["uiPresets"].size() == 2, "preset appended");
  std::string id = added["id"].str();
  Check(id.rfind("preset_imp_", 0) == 0 && !added["isBuiltinBase"].asBool(), "new id");
  std::string logo = added["title"]["logoImagePath"].str();
  Check(logo.rfind("assets/gui/packs/" + id + "/", 0) == 0, "image path rewritten");
  std::string back;
  std::wstring abs = proj + L"\\" + Widen(logo);
  for (wchar_t& c : abs)
    if (c == L'/') c = L'\\';
  Check(ReadFileUtf8(abs, back) && back == png, "image extracted");
  Check(added["name"].str() == "Pack", "name kept");

  // refused archives
  {
    std::wstring bad = root + L"\\bad.zip";
    ZipWriter zw;
    zw.add("readme.txt", std::string("x"));
    zw.save(bad);
    Json a2;
    std::wstring e2;
    Check(!ImportGuiPresetZip(project, proj, bad, a2, e2) && !e2.empty(), "missing preset.json refused");
  }
  {
    // a path that points outside images/ stays as written and nothing is extracted for it
    std::wstring evil = root + L"\\evil.zip";
    ZipWriter zw;
    zw.add("preset.json", std::string(R"({"format":"rennode-gui-pack-v4","preset":{"name":"E","title":{"logoImagePath":"../outside.png"}}})"));
    zw.add("../outside.png", std::string("x"));
    zw.save(evil);
    Json a3;
    std::wstring e3;
    Check(ImportGuiPresetZip(project, proj, evil, a3, e3), "evil import ok");
    Check(a3["title"]["logoImagePath"].str().empty(), "outside path cleared");
    Check(GetFileAttributesW((proj + L"\\outside.png").c_str()) == INVALID_FILE_ATTRIBUTES, "nothing written outside");
  }

  RemoveTree(root);
  std::printf(g_fail ? "gui zip: %d failed\n" : "gui zip: ok\n", g_fail);
  return g_fail ? 1 : 0;
}
