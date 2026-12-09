#include "Account.h"

#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <vector>

#include "Net.h"
#include "Utf.h"

namespace {

// Embedded ECDSA P-256 public key (raw 64-byte X || Y) matching the server's LICENSE_SIGNING_PRIVATE_KEY.
// Public key only — safe to embed in the client binary.
constexpr uint8_t kLicensePubKeyP256[64] = {
    // X (32 bytes)
    0xe9, 0xa4, 0x68, 0x76, 0xf5, 0x28, 0x3e, 0x8a, 0x20, 0x7a, 0xaf, 0xa7, 0xc2, 0xd1, 0xd8, 0xd7,
    0xbd, 0x25, 0x1e, 0x25, 0xb8, 0xab, 0x9f, 0xe8, 0xb9, 0xf3, 0x46, 0x08, 0x36, 0x10, 0x71, 0x63,
    // Y (32 bytes)
    0x56, 0x31, 0xff, 0x27, 0xf4, 0x99, 0xa5, 0xf5, 0x20, 0x69, 0x5a, 0xdc, 0x8d, 0x7a, 0xa7, 0x18,
    0x9d, 0x92, 0x86, 0xeb, 0x78, 0xf7, 0xec, 0xe8, 0x73, 0x17, 0x0f, 0x75, 0x5d, 0xc4, 0xf8, 0xa5,
};

constexpr wchar_t kDefaultApiBase[] = L"https://rennode.com";

int64_t CurrentUtcSec() {
  using namespace std::chrono;
  return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

bool Base64UrlDecode(std::string_view in, std::vector<uint8_t>& out) {
  out.clear();
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '-' || c == '+') return 62;
    if (c == '_' || c == '/') return 63;
    return -1;
  };
  uint32_t buf = 0;
  int bits = 0;
  for (char c : in) {
    if (c == '=') break;
    int v = val(c);
    if (v < 0) return false;
    buf = (buf << 6) | static_cast<uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<uint8_t>((buf >> bits) & 0xFF));
    }
  }
  return true;
}

bool Sha256Bytes(const uint8_t* data, size_t len, uint8_t digest[32]) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  bool ok = false;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
      BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
    if (BCryptHashData(hash, const_cast<PUCHAR>(data), static_cast<ULONG>(len), 0) == 0 &&
        BCryptFinishHash(hash, digest, 32, 0) == 0) {
      ok = true;
    }
  }
  if (hash) BCryptDestroyHash(hash);
  if (alg) BCryptCloseAlgorithmProvider(alg, 0);
  return ok;
}

std::wstring AccountFilePath(const AppPaths& paths) {
  return paths.configDir + L"\\account.dat";
}

std::string DeviceComputerName() {
  wchar_t buf[MAX_COMPUTERNAME_LENGTH + 1] = {};
  DWORD len = static_cast<DWORD>(std::size(buf));
  if (GetComputerNameW(buf, &len)) return Narrow(std::wstring(buf, len));
  return "Windows-PC";
}

void PopulateStateFromUserJson(const Json& user, const std::string& token, AccountState& out) {
  out = AccountState{};
  out.loggedIn = true;
  out.userId = static_cast<int64_t>(user["id"].asNumber(0));
  out.username = user["username"].str();
  out.nickname = user["nickname"].str();
  out.maskedEmail = user["maskedEmail"].str();
  out.role = user["role"].str("user");
  out.planCode = user["planCode"].str("free");
  out.cloudAddon = user["cloudAddon"].str("none");
  out.mustChangePassword = user["mustChangePassword"].asBool(false);
  out.licenseCert = user["licenseCert"].str();
  out.token = token;
  const Json& lic = user["license"];
  if (lic.isObject()) {
    out.licenseKey = lic["licenseKey"].str();
    out.licenseIssuedAt = lic["issuedAt"].str();
  }
  if (out.licenseIssuedAt.empty()) out.licenseIssuedAt = user["planPurchasedAt"].str();
  RefreshAccountCertVerification(out);
}

std::wstring ExtractServerError(const std::string& body, int status) {
  Json j;
  if (Json::Parse(body, j) && j.isObject()) {
    std::string e = j["error"].str();
    if (!e.empty()) return Widen(e);
  }
  return tx("서버 오류가 발생했습니다 ({0}).", {std::to_wstring(status)});
}

std::wstring ExtractServerMessage(const std::string& body, const std::wstring& fallback) {
  Json j;
  if (Json::Parse(body, j) && j.isObject()) {
    std::string m = j["message"].str();
    if (!m.empty()) return Widen(m);
  }
  return fallback;
}

}  // namespace

std::wstring ResolveApiBaseUrl(const AppPaths& paths) {
  Json cfg = ReadConfig(paths);
  std::string overrideUrl = cfg["apiBaseUrl"].str();
  if (!overrideUrl.empty()) {
    while (!overrideUrl.empty() && overrideUrl.back() == '/') overrideUrl.pop_back();
    if (overrideUrl.rfind("https://", 0) == 0 || overrideUrl.rfind("http://127.0.0.1", 0) == 0 ||
        overrideUrl.rfind("http://localhost", 0) == 0) {
      return Widen(overrideUrl);
    }
  }
  return kDefaultApiBase;
}

bool VerifySignedLicenseCert(const std::string& cert, VerifiedLicenseCert& out,
                             const uint8_t* pubKey64Override, int64_t nowUtcOverride) {
  out = VerifiedLicenseCert{};
  size_t dot = cert.find('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 >= cert.size()) return false;
  if (cert.find('.', dot + 1) != std::string::npos) return false;

  std::string_view payloadB64(cert.data(), dot);
  std::string_view sigB64(cert.data() + dot + 1, cert.size() - dot - 1);

  std::vector<uint8_t> payloadBytes, sigBytes;
  if (!Base64UrlDecode(payloadB64, payloadBytes) || !Base64UrlDecode(sigB64, sigBytes)) return false;
  if (sigBytes.size() != 64) return false;

  uint8_t digest[32] = {};
  if (!Sha256Bytes(reinterpret_cast<const uint8_t*>(payloadB64.data()), payloadB64.size(), digest)) return false;

  const uint8_t* pub64 = pubKey64Override ? pubKey64Override : kLicensePubKeyP256;
  std::vector<uint8_t> blob(sizeof(BCRYPT_ECCKEY_BLOB) + 64);
  auto* hdr = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(blob.data());
  hdr->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
  hdr->cbKey = 32;
  std::memcpy(blob.data() + sizeof(BCRYPT_ECCKEY_BLOB), pub64, 64);

  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_KEY_HANDLE key = nullptr;
  bool verified = false;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) == 0 &&
      BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, blob.data(), static_cast<ULONG>(blob.size()), 0) == 0) {
    NTSTATUS st = BCryptVerifySignature(key, nullptr, digest, sizeof digest, sigBytes.data(), static_cast<ULONG>(sigBytes.size()), 0);
    verified = (st == 0);
  }
  if (key) BCryptDestroyKey(key);
  if (alg) BCryptCloseAlgorithmProvider(alg, 0);
  if (!verified) return false;

  Json j;
  std::string payloadStr(reinterpret_cast<const char*>(payloadBytes.data()), payloadBytes.size());
  if (!Json::Parse(payloadStr, j) || !j.isObject()) return false;

  int64_t nowSec = nowUtcOverride > 0 ? nowUtcOverride : CurrentUtcSec();
  int64_t expSec = static_cast<int64_t>(j["exp"].asNumber(0));
  if (expSec > 0 && nowSec > expSec) return false;

  out.userId = static_cast<int64_t>(j["uid"].asNumber(0));
  out.username = j["u"].str();
  out.planCode = j["plan"].str("free");
  out.licenseKey = j["key"].str();
  out.issuedAt = static_cast<int64_t>(j["iat"].asNumber(0));
  out.expiresAt = expSec;
  out.valid = !out.username.empty();
  return out.valid;
}

void RefreshAccountCertVerification(AccountState& state) {
  state.certVerified = false;
  if (!state.loggedIn || state.licenseCert.empty()) return;
  VerifiedLicenseCert vc;
  if (VerifySignedLicenseCert(state.licenseCert, vc) && vc.username == state.username) {
    state.certVerified = true;
    state.planCode = vc.planCode;
    state.licenseKey = vc.licenseKey;
  }
}

bool SaveAccountState(const AppPaths& paths, const AccountState& state) {
  if (!state.loggedIn || state.token.empty()) {
    DeleteFileW(AccountFilePath(paths).c_str());
    return true;
  }
  std::error_code ec;
  std::filesystem::create_directories(paths.configDir, ec);

  Json j = Json::Object();
  j.set("userId", Json::Number(static_cast<double>(state.userId)));
  j.set("username", Json::String(state.username));
  j.set("nickname", Json::String(state.nickname));
  j.set("maskedEmail", Json::String(state.maskedEmail));
  j.set("role", Json::String(state.role));
  j.set("planCode", Json::String(state.planCode));
  j.set("cloudAddon", Json::String(state.cloudAddon));
  j.set("licenseKey", Json::String(state.licenseKey));
  j.set("licenseIssuedAt", Json::String(state.licenseIssuedAt));
  j.set("mustChangePassword", Json::Bool(state.mustChangePassword));
  j.set("licenseCert", Json::String(state.licenseCert));
  j.set("token", Json::String(state.token));
  std::string plain = j.Dump(-1);

  DATA_BLOB inBlob{static_cast<DWORD>(plain.size()), reinterpret_cast<BYTE*>(plain.data())};
  DATA_BLOB outBlob{};
  if (!CryptProtectData(&inBlob, L"RenNodeAccount", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
    return false;
  }

  std::wstring dest = AccountFilePath(paths);
  std::wstring tmp = dest + L".tmp";
  HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  bool ok = false;
  if (f != INVALID_HANDLE_VALUE) {
    DWORD written = 0;
    ok = WriteFile(f, outBlob.pbData, outBlob.cbData, &written, nullptr) && written == outBlob.cbData;
    CloseHandle(f);
    if (ok) ok = MoveFileExW(tmp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(tmp.c_str());
  }
  LocalFree(outBlob.pbData);
  return ok;
}

bool LoadAccountState(const AppPaths& paths, AccountState& out) {
  out = AccountState{};
  std::wstring p = AccountFilePath(paths);
  HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;

  LARGE_INTEGER sz{};
  if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 256 * 1024) {
    CloseHandle(f);
    return false;
  }
  std::vector<BYTE> cipher(static_cast<size_t>(sz.QuadPart));
  DWORD read = 0;
  bool ok = ReadFile(f, cipher.data(), static_cast<DWORD>(cipher.size()), &read, nullptr) && read == cipher.size();
  CloseHandle(f);
  if (!ok) return false;

  DATA_BLOB inBlob{static_cast<DWORD>(cipher.size()), cipher.data()};
  DATA_BLOB plainBlob{};
  if (!CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plainBlob)) {
    return false;
  }

  std::string plain(reinterpret_cast<const char*>(plainBlob.pbData), plainBlob.cbData);
  LocalFree(plainBlob.pbData);

  Json j;
  if (!Json::Parse(plain, j) || !j.isObject()) return false;
  std::string tok = j["token"].str();
  std::string uname = j["username"].str();
  if (tok.empty() || uname.empty()) return false;

  out.loggedIn = true;
  out.userId = static_cast<int64_t>(j["userId"].asNumber(0));
  out.username = uname;
  out.nickname = j["nickname"].str();
  out.maskedEmail = j["maskedEmail"].str();
  out.role = j["role"].str("user");
  out.planCode = j["planCode"].str("free");
  out.cloudAddon = j["cloudAddon"].str("none");
  out.licenseKey = j["licenseKey"].str();
  out.licenseIssuedAt = j["licenseIssuedAt"].str();
  out.mustChangePassword = j["mustChangePassword"].asBool(false);
  out.licenseCert = j["licenseCert"].str();
  out.token = tok;
  RefreshAccountCertVerification(out);
  return true;
}

void ClearAccountState(const AppPaths& paths, AccountState& state) {
  state = AccountState{};
  DeleteFileW(AccountFilePath(paths).c_str());
}

AccountApiResult AccountSendCode(const std::wstring& baseUrl, const std::string& email,
                                 const std::string& purpose, const std::string& username) {
  AccountApiResult r;
  Json body = Json::Object();
  body.set("email", Json::String(email));
  body.set("purpose", Json::String(purpose));
  if (!username.empty()) body.set("username", Json::String(username));

  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/auth/send-code", body.Dump(-1), "", r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    r.ok = true;
    r.message = ExtractServerMessage(resp, tx("인증번호를 이메일로 발송했습니다."));
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}

AccountApiResult AccountRegister(const std::wstring& baseUrl, const std::string& username,
                                 const std::string& email, const std::string& password,
                                 const std::string& code, const std::string& nickname) {
  AccountApiResult r;
  Json body = Json::Object();
  body.set("username", Json::String(username));
  body.set("email", Json::String(email));
  body.set("password", Json::String(password));
  body.set("code", Json::String(code));
  body.set("nickname", Json::String(nickname));
  body.set("clientType", Json::String("app"));
  body.set("deviceName", Json::String(DeviceComputerName()));

  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/auth/register", body.Dump(-1), "", r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    Json j;
    if (Json::Parse(resp, j) && j.isObject() && j["user"].isObject()) {
      PopulateStateFromUserJson(j["user"], j["token"].str(), r.state);
      r.ok = true;
      r.stateUpdated = true;
      r.message = tx("회원가입이 완료되었습니다.");
    } else {
      r.message = tx("서버 응답 형식이 올바르지 않습니다.");
    }
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}

AccountApiResult AccountCheckNickname(const std::wstring& baseUrl, const std::string& nickname) {
  AccountApiResult r;
  Json body = Json::Object();
  body.set("nickname", Json::String(nickname));
  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/auth/nickname/check", body.Dump(-1), "", r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  Json j;
  if (r.httpStatus == 404) {
    r.message = tx("서버가 아직 닉네임 중복 확인을 지원하지 않습니다. 잠시 후 다시 시도해 주세요.");
  } else if (r.httpStatus >= 200 && r.httpStatus < 300 && Json::Parse(resp, j) && j.isObject()) {
    r.ok = j["available"].asBool(false);
    r.nickname = j["nickname"].str();
    r.message = r.ok ? tx("사용할 수 있는 닉네임입니다.") : tx("이미 사용 중인 닉네임입니다.");
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}

AccountApiResult AccountLogin(const std::wstring& baseUrl, const std::string& identifier,
                              const std::string& password) {
  AccountApiResult r;
  Json body = Json::Object();
  body.set("identifier", Json::String(identifier));
  body.set("password", Json::String(password));
  body.set("clientType", Json::String("app"));
  body.set("deviceName", Json::String(DeviceComputerName()));

  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/auth/login", body.Dump(-1), "", r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    Json j;
    if (Json::Parse(resp, j) && j.isObject() && j["user"].isObject()) {
      PopulateStateFromUserJson(j["user"], j["token"].str(), r.state);
      r.ok = true;
      r.stateUpdated = true;
      r.message = tx("로그인되었습니다.");
    } else {
      r.message = tx("서버 응답 형식이 올바르지 않습니다.");
    }
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}

AccountApiResult AccountLogout(const std::wstring& baseUrl, const std::string& token) {
  AccountApiResult r;
  std::string resp;
  std::wstring netErr;
  HttpJsonRequest(L"POST", baseUrl + L"/api/auth/logout", "{}", token, r.httpStatus, resp, netErr);
  r.ok = true;
  r.stateUpdated = true;
  r.message = tx("로그아웃되었습니다.");
  return r;
}

AccountApiResult AccountFindId(const std::wstring& baseUrl, const std::string& email) {
  AccountApiResult r;
  Json body = Json::Object();
  body.set("email", Json::String(email));

  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/auth/find-id", body.Dump(-1), "", r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    r.ok = true;
    r.message = ExtractServerMessage(resp, tx("등록된 계정이 있다면 이메일로 아이디를 발송했습니다."));
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}

AccountApiResult AccountResetPassword(const std::wstring& baseUrl, const std::string& username,
                                      const std::string& email, const std::string& code) {
  AccountApiResult r;
  Json body = Json::Object();
  body.set("username", Json::String(username));
  body.set("email", Json::String(email));
  body.set("code", Json::String(code));

  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/auth/reset-password", body.Dump(-1), "", r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    r.ok = true;
    r.message = ExtractServerMessage(resp, tx("임시 비밀번호를 이메일로 발송했습니다."));
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}

AccountApiResult AccountChangePassword(const std::wstring& baseUrl, const std::string& token,
                                       const std::string& currentPassword, const std::string& newPassword) {
  AccountApiResult r;
  Json body = Json::Object();
  body.set("currentPassword", Json::String(currentPassword));
  body.set("newPassword", Json::String(newPassword));

  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/auth/change-password", body.Dump(-1), token, r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    r.ok = true;
    r.message = ExtractServerMessage(resp, tx("비밀번호가 변경되었습니다."));
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}

AccountApiResult AccountSetNickname(const std::wstring& baseUrl, const std::string& token, const std::string& nickname) {
  AccountApiResult r;
  Json body = Json::Object();
  body.set("nickname", Json::String(nickname));
  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/auth/nickname", body.Dump(-1), token, r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    Json j;
    if (Json::Parse(resp, j) && j.isObject() && j["user"].isObject()) {
      PopulateStateFromUserJson(j["user"], token, r.state);
      r.stateUpdated = true;
    }
    r.ok = true;
    r.message = ExtractServerMessage(resp, tx("닉네임이 변경되었습니다."));
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}

AccountApiResult AccountFetchMe(const std::wstring& baseUrl, const std::string& token) {
  AccountApiResult r;
  if (token.empty()) return r;
  std::string resp;
  std::wstring netErr;
  if (!HttpJsonRequest(L"GET", baseUrl + L"/api/auth/me", "", token, r.httpStatus, resp, netErr)) {
    r.message = netErr;
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    Json j;
    if (Json::Parse(resp, j) && j.isObject() && j["user"].isObject()) {
      PopulateStateFromUserJson(j["user"], token, r.state);
      r.ok = true;
      r.stateUpdated = true;
    }
  } else {
    r.message = ExtractServerError(resp, r.httpStatus);
  }
  return r;
}
