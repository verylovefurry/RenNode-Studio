#include <windows.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include "../src/App.h"
#include "../src/Exporter.h"
#include "../src/Json.h"
#include "../src/ProjectDefaults.h"
#include "../src/Utf.h"
#include "../src/Watermark.h"
#include "../src/Zip.h"

namespace fs = std::filesystem;

namespace {

// Minimal valid 1x1 RGBA PNG (67 bytes) for testing PNG rnFd ancillary chunk injection & detection.
const uint8_t kMinimalPng[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4,
    0x89, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0xF8, 0xCF, 0xC0, 0xF0,
    0x1F, 0x00, 0x05, 0x00, 0x01, 0xFF, 0x89, 0x99, 0x3D, 0x1D, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45,
    0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
};

void WriteLE32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>(v & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

// Wraps uncompressed bytes into a valid zlib stored-block stream (RFC 1950 + RFC 1951 BTYPE=00)
// so we can synthesize an authentic RENPY RPC2 (.rpyc) file without any external library!
std::vector<uint8_t> MakeZlibStored(const std::string& payload) {
  std::vector<uint8_t> z;
  z.push_back(0x78);  // CMF: deflate, 32K window
  z.push_back(0x01);  // FLG: valid checksum (0x7801 % 31 == 0)
  size_t off = 0;
  while (off < payload.size() || payload.empty()) {
    size_t chunk = std::min<size_t>(65535, payload.size() - off);
    bool last = (off + chunk >= payload.size());
    z.push_back(last ? 0x01 : 0x00);
    uint16_t len = static_cast<uint16_t>(chunk);
    uint16_t nlen = static_cast<uint16_t>(~len);
    z.push_back(static_cast<uint8_t>(len & 0xFF));
    z.push_back(static_cast<uint8_t>(len >> 8));
    z.push_back(static_cast<uint8_t>(nlen & 0xFF));
    z.push_back(static_cast<uint8_t>(nlen >> 8));
    z.insert(z.end(), payload.begin() + static_cast<ptrdiff_t>(off), payload.begin() + static_cast<ptrdiff_t>(off + chunk));
    off += chunk;
    if (payload.empty()) break;
  }
  // Adler-32 trailer (not checked by Inflate but standard RFC 1950)
  uint32_t a = 1, b = 0;
  for (uint8_t c : payload) {
    a = (a + c) % 65521;
    b = (b + a) % 65521;
  }
  uint32_t adler = (b << 16) | a;
  z.push_back(static_cast<uint8_t>((adler >> 24) & 0xFF));
  z.push_back(static_cast<uint8_t>((adler >> 16) & 0xFF));
  z.push_back(static_cast<uint8_t>((adler >> 8) & 0xFF));
  z.push_back(static_cast<uint8_t>(adler & 0xFF));
  return z;
}

std::vector<uint8_t> MakeSyntheticRpyc(const std::string& innerAstText) {
  std::vector<uint8_t> z = MakeZlibStored(innerAstText);
  std::vector<uint8_t> rpyc;
  const char hdr[] = "RENPY RPC2";
  rpyc.insert(rpyc.end(), hdr, hdr + 10);
  uint32_t start = 10 + 12 + 12;
  WriteLE32(rpyc, 1);                             // slot 1
  WriteLE32(rpyc, start);                         // offset
  WriteLE32(rpyc, static_cast<uint32_t>(z.size()));  // len
  WriteLE32(rpyc, 0);                             // terminator slot
  WriteLE32(rpyc, 0);
  WriteLE32(rpyc, 0);
  rpyc.insert(rpyc.end(), z.begin(), z.end());
  return rpyc;
}

bool WriteBytes(const fs::path& p, const void* data, size_t len) {
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(static_cast<const char*>(data), static_cast<std::streamsize>(len));
  return f.good();
}

}  // namespace

int wmain() {
  int failed = 0;
  auto check = [&](bool cond, const char* msg) {
    if (!cond) {
      printf("FAIL: %s\n", msg);
      ++failed;
    }
  };

  // 1. Cryptographic token verification & tamper rejection
  Json proj = CreateBlankProject("proj_wm_test", "Watermark Test", "2026-01-01T00:00:00.000Z");
  FreeWatermarkToken tok = GenerateFreeToken(proj, 1770000000u);
  check(tok.valid && tok.edition == 'F' && tok.exportUtc == 1770000000u, "GenerateFreeToken valid");

  uint8_t corrupted[24];
  std::memcpy(corrupted, tok.raw, 24);
  corrupted[12] ^= 0x01;
  FreeWatermarkToken badTok;
  check(!VerifyFreeToken(corrupted, badTok), "VerifyFreeToken rejects tampered bit");

  // 2. Full export test into temp directory
  fs::path tmpRoot = fs::temp_directory_path() / L"rennode_wm_test";
  std::error_code ec;
  fs::remove_all(tmpRoot, ec);
  fs::create_directories(tmpRoot / L"assets" / L"bg", ec);
  fs::create_directories(tmpRoot / L"game", ec);
  WriteBytes(tmpRoot / L"assets" / L"bg" / L"room.png", kMinimalPng, sizeof(kMinimalPng));
  WriteFileUtf8((tmpRoot / L"game" / L"gui.rpy").wstring(), "init python:\n    gui.init(1280, 720)\n");
  WriteFileUtf8((tmpRoot / L"game" / L"options.rpy").wstring(), "define config.name = _(\"Test\")\ndefine config.version = \"1.0\"\n");

  RenpySdkInfo fakeSdk;
  ExportResult er;
  std::wstring err;
  bool ok = ExportRenpyProjectFolder(proj, tmpRoot.wstring(), fakeSdk, er, err);
  check(ok, "ExportRenpyProjectFolder succeeded");

  // 2a. Full directory inspection (intact)
  WatermarkReport fullRep = InspectWatermarkPath(er.gameDir);
  check(fullRep.verifiedFreeEdition, "Full folder verified as Free Edition");
  check(fullRep.visibleWatermarkIntact, "Visible watermark reported intact");
  check(!fullRep.tamperSuspected, "No false tamper alert on intact export");
  check(fullRep.visibleHookCount == 4, "All 4 distributed visible watermark hooks detected");
  check(fullRep.countAst >= 5, "AST tokens embedded across multiple scripts");
  check(fullRep.countStego >= 5, "Whitespace stego embedded across multiple scripts");
  check(fullRep.countPng >= 1, "PNG rnFd chunk embedded in exported PNG");

  // Verify no plain-text 'Made with RenNode' literal inside visible hooks,
  // and verify pre-title one-time splashscreen is emitted instead of permanent gameplay overlay_screens.
  std::string transText, guiSupText;
  ReadFileUtf8((fs::path(er.gameDir) / L"rennode_transforms.rpy").wstring(), transText);
  if (!ReadFileUtf8((fs::path(er.gameDir) / L"rennode_guisupport.rpy").wstring(), guiSupText)) {
    ReadFileUtf8((fs::path(er.gameDir) / L"rennode_metrics.rpy").wstring(), guiSupText);
  }
  check(transText.find("Made with RenNode") == std::string::npos, "No plain-text watermark literal in rennode_transforms.rpy");
  check(guiSupText.find("screen _rn_layout_guide():") != std::string::npos, "Splash watermark screen defined");
  check(guiSupText.find("label splashscreen:") != std::string::npos, "One-time pre-title splashscreen label defined");
  check(guiSupText.find("config.overlay_screens.append") == std::string::npos, "No permanent overlay_screens watermark during gameplay");

  // 2b. Single-file forensic inspections
  WatermarkReport oneScript = InspectWatermarkPath((fs::path(er.gameDir) / L"script.rpy").wstring());
  check(oneScript.verifiedFreeEdition && oneScript.countAst == 1 && oneScript.countStego == 1,
        "Single script.rpy proves Free Edition via AST + Stego");

  WatermarkReport onePng = InspectWatermarkPath((fs::path(er.gameDir) / L"assets" / L"bg" / L"room.png").wstring());
  check(onePng.verifiedFreeEdition && onePng.countPng == 1, "Single PNG asset proves Free Edition via rnFd chunk");

  // 2c. Compiled .rpyc and .rpa archive forensic inspections
  std::string scriptText;
  ReadFileUtf8((fs::path(er.gameDir) / L"script.rpy").wstring(), scriptText);
  std::vector<uint8_t> rpycBytes = MakeSyntheticRpyc(scriptText);
  fs::path rpycPath = tmpRoot / L"compiled_only.rpyc";
  WriteBytes(rpycPath, rpycBytes.data(), rpycBytes.size());
  WatermarkReport rpycRep = InspectWatermarkPath(rpycPath.wstring());
  check(rpycRep.verifiedFreeEdition && rpycRep.countRpyc == 1, "Compiled .rpyc proves Free Edition");

  // Build a synthetic RPA-3.0 archive containing the watermarked PNG + RPYC
  std::vector<uint8_t> pngBytes;
  {
    std::ifstream pf(fs::path(er.gameDir) / L"assets" / L"bg" / L"room.png", std::ios::binary | std::ios::ate);
    auto sz = pf.tellg();
    pngBytes.resize(static_cast<size_t>(sz));
    pf.seekg(0);
    pf.read(reinterpret_cast<char*>(pngBytes.data()), sz);
  }
  std::vector<uint8_t> rpa;
  const char rpaHdr[] = "RPA-3.0 0000000000000000 00000000\n";
  rpa.insert(rpa.end(), rpaHdr, rpaHdr + sizeof(rpaHdr) - 1);
  rpa.insert(rpa.end(), pngBytes.begin(), pngBytes.end());
  rpa.insert(rpa.end(), rpycBytes.begin(), rpycBytes.end());
  fs::path rpaPath = tmpRoot / L"archive.rpa";
  WriteBytes(rpaPath, rpa.data(), rpa.size());
  WatermarkReport rpaRep = InspectWatermarkPath(rpaPath.wstring());
  check(rpaRep.verifiedFreeEdition && rpaRep.countRpa >= 2, "RPA archive proves Free Edition from embedded PNG + RPYC");

  // 3. Tamper simulation: strip ALL visible watermark hooks AND AST init blocks from scripts!
  for (const auto& entry : fs::recursive_directory_iterator(er.gameDir, ec)) {
    if (!entry.is_regular_file(ec)) continue;
    if (entry.path().extension() != L".rpy") continue;
    std::string txt;
    if (!ReadFileUtf8(entry.path().wstring(), txt)) continue;
    // Strip everything starting from any watermark/init block we appended, while keeping earlier script lines
    // (note: trailing-space stego sits on the first 50 lines of the file, AND PNG chunks remain!)
    size_t cut = txt.find("\ninit -90 python:");
    if (cut == std::string::npos) cut = txt.find("\ninit -88 python:");
    if (cut == std::string::npos) cut = txt.find("\ninit -86 python:");
    if (cut == std::string::npos) cut = txt.find("\ninit 997 python:");
    if (cut == std::string::npos) cut = txt.find("\ninit -95 python:");
    if (cut != std::string::npos) {
      txt.resize(cut);
      WriteFileUtf8(entry.path().wstring(), txt);
    }
  }
  WatermarkReport tamperedRep = InspectWatermarkPath(er.gameDir);
  check(tamperedRep.verifiedFreeEdition, "Tampered game STILL verified as Free Edition");
  check(tamperedRep.visibleHookCount == 0 && tamperedRep.tamperSuspected, "Tamper suspected flag raised after stripping visible watermark");
  check(tamperedRep.countPng >= 1 || tamperedRep.countStego >= 1, "Forensic PNG/Stego evidence survived complete visible-watermark stripping");

  // 4. Clean non-RenNode directory -> zero false positives
  fs::path cleanDir = tmpRoot / L"clean_game";
  fs::create_directories(cleanDir, ec);
  WriteFileUtf8((cleanDir / L"script.rpy").wstring(), "label start:\n    \"Hello world\"\n    return\n");
  WriteBytes(cleanDir / L"bg.png", kMinimalPng, sizeof(kMinimalPng));
  WatermarkReport cleanRep = InspectWatermarkPath(cleanDir.wstring());
  check(!cleanRep.verifiedFreeEdition && cleanRep.visibleHookCount == 0 && cleanRep.findings.empty(),
        "Clean non-RenNode game produces zero false positives");

  fs::remove_all(tmpRoot, ec);
  if (failed == 0) {
    printf("PASS Watermark: all 6 layers (visible 4-hook, AST, stego, PNG rnFd, RPYC, RPA) + tamper detection ok\n");
  }
  return failed ? 1 : 0;
}
