#include <windows.h>
#include <bcrypt.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "../src/Account.h"
#include "../src/App.h"
#include "../src/Exporter.h"
#include "../src/Json.h"
#include "../src/ProjectDefaults.h"
#include "../src/Watermark.h"

namespace {

std::string Base64UrlEncode(const uint8_t* data, size_t len) {
  static const char* kTab = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string out;
  out.reserve((len + 2) / 3 * 4);
  for (size_t i = 0; i < len; i += 3) {
    uint32_t v = static_cast<uint32_t>(data[i]) << 16;
    if (i + 1 < len) v |= static_cast<uint32_t>(data[i + 1]) << 8;
    if (i + 2 < len) v |= static_cast<uint32_t>(data[i + 2]);
    out.push_back(kTab[(v >> 18) & 63]);
    out.push_back(kTab[(v >> 12) & 63]);
    if (i + 1 < len) out.push_back(kTab[(v >> 6) & 63]);
    if (i + 2 < len) out.push_back(kTab[v & 63]);
  }
  return out;
}

bool SignTestCertP256(const std::string& payloadJson, std::string& certOut, uint8_t pub64Out[64]) {
  BCRYPT_ALG_HANDLE ecAlg = nullptr;
  BCRYPT_KEY_HANDLE key = nullptr;
  BCRYPT_ALG_HANDLE shaAlg = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  bool ok = false;

  if (BCryptOpenAlgorithmProvider(&ecAlg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) == 0 &&
      BCryptGenerateKeyPair(ecAlg, &key, 256, 0) == 0 &&
      BCryptFinalizeKeyPair(key, 0) == 0) {
    ULONG pubSize = 0;
    if (BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, nullptr, 0, &pubSize, 0) == 0 &&
        pubSize == sizeof(BCRYPT_ECCKEY_BLOB) + 64) {
      std::vector<uint8_t> pubBlob(pubSize);
      if (BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, pubBlob.data(), pubSize, &pubSize, 0) == 0) {
        std::memcpy(pub64Out, pubBlob.data() + sizeof(BCRYPT_ECCKEY_BLOB), 64);

        std::string payloadB64 = Base64UrlEncode(reinterpret_cast<const uint8_t*>(payloadJson.data()), payloadJson.size());
        uint8_t digest[32] = {};
        if (BCryptOpenAlgorithmProvider(&shaAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
            BCryptCreateHash(shaAlg, &hash, nullptr, 0, nullptr, 0, 0) == 0 &&
            BCryptHashData(hash, reinterpret_cast<PUCHAR>(payloadB64.data()), static_cast<ULONG>(payloadB64.size()), 0) == 0 &&
            BCryptFinishHash(hash, digest, sizeof digest, 0) == 0) {
          ULONG sigLen = 0;
          uint8_t sig[64] = {};
          if (BCryptSignHash(key, nullptr, digest, sizeof digest, sig, sizeof sig, &sigLen, 0) == 0 && sigLen == 64) {
            certOut = payloadB64 + "." + Base64UrlEncode(sig, sigLen);
            ok = true;
          }
        }
      }
    }
  }
  if (hash) BCryptDestroyHash(hash);
  if (shaAlg) BCryptCloseAlgorithmProvider(shaAlg, 0);
  if (key) BCryptDestroyKey(key);
  if (ecAlg) BCryptCloseAlgorithmProvider(ecAlg, 0);
  return ok;
}

}  // namespace

int main() {
  // 1. ECDSA P-256 IEEE-P1363 certificate verification (valid / tampered / expired)
  uint8_t pub64[64] = {};
  std::string cert;
  std::string payload = R"({"v":1,"uid":42,"u":"minong","plan":"pro","key":"RNND-PRO-ABCD-EFGH-JKLM","iat":1700000000,"exp":1800000000})";
  if (!SignTestCertP256(payload, cert, pub64)) {
    std::fprintf(stderr, "FAIL: SignTestCertP256 failed\n");
    return 1;
  }

  VerifiedLicenseCert vc;
  if (!VerifySignedLicenseCert(cert, vc, pub64, 1750000000)) {
    std::fprintf(stderr, "FAIL: valid ECDSA P-256 cert rejected\n");
    return 1;
  }
  if (vc.username != "minong" || vc.planCode != "pro" || vc.licenseKey != "RNND-PRO-ABCD-EFGH-JKLM") {
    std::fprintf(stderr, "FAIL: decoded cert fields mismatch\n");
    return 1;
  }

  // Tampered payload must fail
  std::string tampered = cert;
  tampered[5] = (tampered[5] == 'A') ? 'B' : 'A';
  if (VerifySignedLicenseCert(tampered, vc, pub64, 1750000000)) {
    std::fprintf(stderr, "FAIL: tampered cert accepted\n");
    return 1;
  }

  // Expired cert must fail
  if (VerifySignedLicenseCert(cert, vc, pub64, 1900000000)) {
    std::fprintf(stderr, "FAIL: expired cert accepted\n");
    return 1;
  }

  // Wrong public key (production key vs test key) must fail
  if (VerifySignedLicenseCert(cert, vc, nullptr, 1750000000)) {
    std::fprintf(stderr, "FAIL: cert verified with wrong key\n");
    return 1;
  }

  // 2. DPAPI encrypted SaveAccountState / LoadAccountState round-trip
  namespace fs = std::filesystem;
  fs::path tmpDir = fs::temp_directory_path() / L"rennode_account_test";
  std::error_code ec;
  fs::remove_all(tmpDir, ec);
  fs::create_directories(tmpDir, ec);

  AppPaths paths;
  paths.configDir = tmpDir.wstring();
  AccountState saved;
  saved.loggedIn = true;
  saved.userId = 42;
  saved.username = "minong";
  saved.maskedEmail = "mi****@example.com";
  saved.planCode = "pro";
  saved.licenseKey = "RNND-PRO-ABCD-EFGH-JKLM";
  saved.token = "secret-bearer-token-12345";
  if (!SaveAccountState(paths, saved)) {
    std::fprintf(stderr, "FAIL: SaveAccountState failed\n");
    return 1;
  }

  AccountState loaded;
  if (!LoadAccountState(paths, loaded) || !loaded.loggedIn || loaded.username != "minong" || loaded.token != "secret-bearer-token-12345") {
    std::fprintf(stderr, "FAIL: LoadAccountState round-trip failed\n");
    return 1;
  }
  // Unverified cert must NOT grant paid license even if planCode was tampered in JSON
  if (loaded.hasPaidLicense()) {
    std::fprintf(stderr, "FAIL: unverified license treated as paid\n");
    return 1;
  }
  ClearAccountState(paths, loaded);
  if (loaded.loggedIn || fs::exists(tmpDir / L"account.dat")) {
    std::fprintf(stderr, "FAIL: ClearAccountState did not remove account.dat\n");
    return 1;
  }

  // 3. Exporter watermark bypass for paidLicense=true vs Free watermark for paidLicense=false
  fs::path projFree = tmpDir / L"proj_free";
  fs::path projPaid = tmpDir / L"proj_paid";
  fs::create_directories(projFree, ec);
  fs::create_directories(projPaid, ec);
  Json proj = CreateBlankProject("test_proj", "Test Game", "2026-12-09T00:00:00Z");
  RenpySdkInfo dummySdk;
  ExportResult exFree, exPaid;
  std::wstring err;
  if (!ExportRenpyProjectFolder(proj, projFree.wstring(), dummySdk, exFree, err, false)) {
    std::fprintf(stderr, "FAIL: free export failed\n");
    return 1;
  }
  if (!ExportRenpyProjectFolder(proj, projPaid.wstring(), dummySdk, exPaid, err, true)) {
    std::fprintf(stderr, "FAIL: paid export failed\n");
    return 1;
  }

  WatermarkReport repFree = InspectWatermarkPath(exFree.gameDir);
  WatermarkReport repPaid = InspectWatermarkPath(exPaid.gameDir);
  if (!repFree.verifiedFreeEdition) {
    std::fprintf(stderr, "FAIL: free export missing watermark\n");
    return 1;
  }
  if (repPaid.verifiedFreeEdition || repPaid.visibleHookCount != 0) {
    std::fprintf(stderr, "FAIL: paid export still contained free watermark\n");
    return 1;
  }

  fs::remove_all(tmpDir, ec);
  std::printf("OK: account_test (ECDSA P-256 CNG verify, DPAPI storage, Free/Paid watermark gating)\n");
  return 0;
}
