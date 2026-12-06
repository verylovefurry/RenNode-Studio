// Asset file rules vs the Electron app (studioService safeFileStem / importAsset / renameAsset) and the
// project-wide path rewrite used when a file is renamed. Works in a temporary folder only.
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <string>

#include "../src/AssetFiles.h"
#include "../src/Json.h"
#include "../src/Utf.h"

namespace {
int g_fail = 0;
void Check(bool ok, const char* what) {
  if (!ok) {
    ++g_fail;
    std::printf("FAIL %s\n", what);
  }
}
}  // namespace

int wmain() {
  // Expected values computed with the Electron regex (String.normalize('NFC') + \p{L}\p{N}).
  struct Case {
    const wchar_t* in;
    const wchar_t* out;
  } cases[] = {{L"에일린 미소", L"에일린_미소"},
               {L"eileen happy.v2", L"eileen_happy_v2"},
               {L"  __a__b__  ", L"a_b"},
               {L"Café crème", L"Café_crème"},
               {L"ﾃｽﾄ 画像", L"ﾃｽﾄ_画像"},
               {L"角色-01", L"角色-01"},
               {L"\U0001F600smile\U0001F600", L"smile"},
               {L"a/b\\c:d*e?f\"g<h>i|j", L"a_b_c_d_e_f_g_h_i_j"},
               {L"it's", L"it_s"},
               {L"...", L""},
               {L"Ｆｕｌｌ１２３", L"Ｆｕｌｌ１２３"},
               {L"école", L"école"}};
  int n = 0;
  for (const Case& c : cases) {
    std::wstring got = SafeFileStem(c.in);
    if (got != c.out) {
      ++g_fail;
      std::printf("FAIL SafeFileStem(%s) = %s, expected %s\n", Narrow(c.in).c_str(), Narrow(got).c_str(), Narrow(c.out).c_str());
    }
    ++n;
  }
  Check(SafeFileStem(std::wstring(70, L'x')).size() == 60, "stem is cut at 60");
  Check(SafeFileStem(std::wstring(160, L'한')).size() == 60, "Korean stem is cut at 60");

  // Import, rename and collisions in a scratch project folder.
  wchar_t tmp[MAX_PATH];
  GetTempPathW(MAX_PATH, tmp);
  std::wstring root = std::wstring(tmp) + L"rennode_asset_test_" + std::to_wstring(GetCurrentProcessId());
  CreateDirectoryW(root.c_str(), nullptr);
  std::wstring src = root + L"\\원본 그림.PNG";
  WriteFileUtf8(src, "not really a png");
  std::string rel, rel2;
  std::wstring err;
  Check(ImportAssetFile(root, "characters", src, rel, err), "import succeeds");
  Check(rel.rfind("assets/characters/원본_그림_", 0) == 0 && rel.size() > 4 && rel.substr(rel.size() - 4) == ".png", "imported name keeps Korean, lower-case ext");
  Check(HasNonEnglishName(rel), "non-English name detected");
  Check(!HasNonEnglishName("assets/bg/한글폴더/plain.png"), "only the file name counts");
  Check(RenameAssetFile(root, rel, L"eileen smile", rel2, err) && rel2 == "assets/characters/eileen_smile.png", "rename to a safe stem");
  std::string rel3;
  Check(ImportAssetFile(root, "characters", src, rel3, err), "second import");
  std::string rel4;
  Check(RenameAssetFile(root, rel3, L"eileen smile", rel4, err) && rel4 == "assets/characters/eileen_smile_2.png", "taken name gets _2");
  std::string same;
  Check(RenameAssetFile(root, rel2, L"eileen_smile", same, err) && same == rel2, "renaming to its own name keeps it");
  std::string bad;
  Check(!RenameAssetFile(root, "../outside.png", L"x", bad, err), "paths outside assets are refused");
  Check(!RenameAssetFile(root, rel2, L"...", bad, err), "empty stem is refused");

  // Path rewrite and animation pruning.
  Json p;
  Json::Parse(R"({"characters":[{"sprites":[{"filePath":"a.png"}]}],"nodes":[{"data":{"img":"a.png","keep":"a.png.bak"}}],)"
              R"("animations":{"a.png":{"frames":[]},"gone.png":{"frames":[]}}})",
              p);
  ReplaceStringDeep(p, "a.png", "b.png");
  Check(p["characters"][0]["sprites"][0]["filePath"].str() == "b.png" && p["nodes"][0]["data"]["img"].str() == "b.png" &&
            p["nodes"][0]["data"]["keep"].str() == "a.png.bak",
        "ReplaceStringDeep replaces whole strings only");
  Check(p["animations"].find("a.png") != nullptr, "object keys are untouched");
  PruneAnimations(p);
  Check(p["animations"].find("gone.png") == nullptr && p["animations"].find("a.png") == nullptr, "unreferenced animations are pruned");

  // clean up the scratch folder
  SHFILEOPSTRUCTW op{};
  std::wstring from = root + L'\0';
  op.wFunc = FO_DELETE;
  op.pFrom = from.c_str();
  op.fFlags = FOF_NO_UI;
  SHFileOperationW(&op);

  std::printf("stems %d, file ops checked, failures %d\n", n, g_fail);
  return g_fail ? 1 : 0;
}
