#include <cstdio>
#include <filesystem>
#include <string>

#include "../src/App.h"
#include "../src/Updater.h"

namespace fs = std::filesystem;

namespace {
int g_fail = 0;
void Check(bool ok, const char* msg) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}
}  // namespace

int main() {
  // 1. SemVer normalization & comparison
  Check(NormalizeVersion("v1.0.1") == "1.0.1", "NormalizeVersion strips v");
  Check(NormalizeVersion("V2.3.4-beta.1") == "2.3.4", "NormalizeVersion strips pre-release");
  Check(CompareSemVer("1.0.1", "1.0.0") > 0, "1.0.1 > 1.0.0");
  Check(CompareSemVer("v1.0.0", "1.0.0") == 0, "v1.0.0 == 1.0.0");
  Check(CompareSemVer("1.2.0", "1.10.0") < 0, "1.2.0 < 1.10.0");
  Check(CompareSemVer("2.0.0", "1.9.9") > 0, "2.0.0 > 1.9.9");

  // 2. GitHub Releases JSON parsing & preferred Setup .exe asset selection
  std::string sampleJson = R"JSON({
    "tag_name": "v9.9.9",
    "name": "RenNode Studio v9.9.9",
    "draft": false,
    "body": "- 플러그인 자동 등록 추가\n- UI 개선",
    "html_url": "https://github.com/verylovefurry/RenNode-Studio/releases/tag/v9.9.9",
    "assets": [
      {"name": "source.zip", "size": 1024, "browser_download_url": "https://example.com/source.zip"},
      {"name": "RenNodeStudio-Setup-9.9.9.exe", "size": 4500000, "browser_download_url": "https://example.com/RenNodeStudio-Setup-9.9.9.exe"}
    ]
  })JSON";
  UpdateReleaseInfo info;
  std::wstring err;
  Check(ParseGithubReleaseJson(sampleJson, info, err), "ParseGithubReleaseJson succeeds");
  Check(info.version == "9.9.9", "parsed version == 9.9.9");
  Check(info.assetName == "RenNodeStudio-Setup-9.9.9.exe", "preferred Setup .exe asset selected");
  Check(info.assetSize == 4500000, "asset size parsed");

  // 3. Auto-check opt-out ("이 버전 유지") blocks ALL future startup prompts even for newer versions
  fs::path tmpDir = fs::temp_directory_path() / L"rennode_updater_test";
  std::error_code ec;
  fs::remove_all(tmpDir, ec);
  fs::create_directories(tmpDir, ec);
  AppPaths paths;
  paths.configDir = tmpDir.wstring();

  Check(!IsAutoUpdateCheckDisabled(paths), "auto-check enabled by default");
  Check(ShouldPromptForRelease(paths, info), "prompts for v9.9.9 when enabled");

  SetAutoUpdateCheckDisabled(paths, true);
  Check(IsAutoUpdateCheckDisabled(paths), "auto-check disabled persisted");
  Check(!ShouldPromptForRelease(paths, info), "does NOT prompt for v9.9.9 when disabled");

  UpdateReleaseInfo newer = info;
  newer.version = "2.0.0";
  Check(!ShouldPromptForRelease(paths, newer), "does NOT prompt even for v2.0.0 when disabled");

  SetAutoUpdateCheckDisabled(paths, false);
  Check(ShouldPromptForRelease(paths, newer), "prompts again after manual re-enable");

  fs::remove_all(tmpDir, ec);

  if (g_fail == 0) {
    std::printf("PASS Updater: SemVer, GitHub Release JSON, Setup asset pick, keep-version opt-out persistence ok\n");
    return 0;
  }
  return 1;
}
