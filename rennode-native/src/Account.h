#pragma once
#include <cstdint>
#include <string>

#include "App.h"
#include "Json.h"

// Native account, Brevo email verification, and ECDSA P-256 signed license verification.
// Zero third-party libraries: uses WinHTTP, Windows CNG (BCrypt), and Windows DPAPI (Crypt32).

struct VerifiedLicenseCert {
  int64_t userId = 0;
  std::string username;
  std::string planCode;    // "free" | "pro" | "creator"
  std::string licenseKey;  // "RNND-PRO-..." | "RNND-CRT-..." | ""
  int64_t issuedAt = 0;
  int64_t expiresAt = 0;
  bool valid = false;
};

struct AccountState {
  bool loggedIn = false;
  int64_t userId = 0;
  std::string username;
  std::string nickname;  // display name, unique, up to 20 characters (empty = not set)
  std::string maskedEmail;
  std::string role = "user";
  std::string planCode = "free";  // "free" | "pro" | "creator"
  std::string cloudAddon = "none";  // "none" | "cloud_basic" | "cloud_team"
  std::string licenseKey;
  std::string licenseIssuedAt;  // ISO-8601 time the active paid license was issued (empty = none)
  bool mustChangePassword = false;
  std::string licenseCert;
  bool certVerified = false;
  std::string token;  // Bearer session token (encrypted at rest via DPAPI)

  bool hasPaidLicense() const {
    return loggedIn && certVerified && (planCode == "pro" || planCode == "creator") && !licenseKey.empty();
  }
  bool canHostCloud() const {
    return loggedIn && (cloudAddon == "cloud_basic" || cloudAddon == "cloud_team" || role == "admin");
  }
  int maxCloudMembers() const {
    if (!loggedIn) return 0;
    if (cloudAddon == "cloud_team" || role == "admin") return 5;
    if (cloudAddon == "cloud_basic") return 2;
    return 0;
  }
};

struct AccountApiResult {
  bool ok = false;
  int httpStatus = 0;
  std::wstring message;
  AccountState state;
  bool stateUpdated = false;
  std::string nickname;  // nickname check: the server's normalized form of the checked nickname
};

// Base URL of the RenNode account API (default: https://rennode.com; overridable via studio-config.json "apiBaseUrl").
std::wstring ResolveApiBaseUrl(const AppPaths& paths);

// Cryptographically verifies an ECDSA P-256 (SHA-256, IEEE-P1363 64-byte signature) licenseCert token
// using Windows CNG. Pass `pubKey64Override` (raw 64-byte X||Y) in unit tests or nullptr for the embedded production key.
bool VerifySignedLicenseCert(const std::string& cert, VerifiedLicenseCert& out,
                             const uint8_t* pubKey64Override = nullptr, int64_t nowUtcOverride = 0);

// DPAPI-encrypted persistence (%APPDATA%\rennode-studio\account.dat).
bool SaveAccountState(const AppPaths& paths, const AccountState& state);
bool LoadAccountState(const AppPaths& paths, AccountState& out);
void ClearAccountState(const AppPaths& paths, AccountState& state);

// Re-verifies licenseCert in memory and updates state.certVerified / effective plan.
void RefreshAccountCertVerification(AccountState& state);

// Blocking network calls (invoke via RunInBackground on a worker thread).
AccountApiResult AccountSendCode(const std::wstring& baseUrl, const std::string& email,
                                 const std::string& purpose, const std::string& username = "");
AccountApiResult AccountRegister(const std::wstring& baseUrl, const std::string& username,
                                 const std::string& email, const std::string& password,
                                 const std::string& code, const std::string& nickname);
// Asks whether a nickname is free before signing up. ok is true only when it is available.
AccountApiResult AccountCheckNickname(const std::wstring& baseUrl, const std::string& nickname);
AccountApiResult AccountLogin(const std::wstring& baseUrl, const std::string& identifier,
                              const std::string& password);
AccountApiResult AccountLogout(const std::wstring& baseUrl, const std::string& token);
AccountApiResult AccountFindId(const std::wstring& baseUrl, const std::string& email);
AccountApiResult AccountResetPassword(const std::wstring& baseUrl, const std::string& username,
                                      const std::string& email, const std::string& code);
AccountApiResult AccountChangePassword(const std::wstring& baseUrl, const std::string& token,
                                       const std::string& currentPassword, const std::string& newPassword);
// Sets or clears (empty) the display nickname. On success `state` holds the refreshed profile.
AccountApiResult AccountSetNickname(const std::wstring& baseUrl, const std::string& token, const std::string& nickname);
AccountApiResult AccountFetchMe(const std::wstring& baseUrl, const std::string& token);
