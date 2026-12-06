#include "Updater.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <vector>

#include "Json.h"
#include "Net.h"
#include "Sdk.h"
#include "Utf.h"

namespace {

std::string LowerAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string TrimS(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::vector<int> SplitVersionNums(const std::string& raw) {
  std::string s = NormalizeVersion(raw);
  std::vector<int> parts;
  size_t pos = 0;
  while (pos <= s.size()) {
    size_t dot = s.find('.', pos);
    std::string tok = (dot == std::string::npos) ? s.substr(pos) : s.substr(pos, dot - pos);
    int val = 0;
    for (char c : tok) {
      if (std::isdigit(static_cast<unsigned char>(c))) val = val * 10 + (c - '0');
      else break;
    }
    parts.push_back(val);
    if (dot == std::string::npos) break;
    pos = dot + 1;
  }
  while (parts.size() < 3) parts.push_back(0);
  return parts;
}

bool EndsWithAscii(const std::string& s, const char* suffix) {
  size_t n = std::strlen(suffix);
  return s.size() >= n && LowerAscii(s.substr(s.size() - n)) == LowerAscii(suffix);
}

std::wstring SafeFileName(const std::string& raw) {
  std::wstring w = Widen(raw);
  std::wstring out;
  for (wchar_t c : w) {
    if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' || c == L'"' || c == L'<' || c == L'>' || c == L'|')
      out.push_back(L'_');
    else
      out.push_back(c);
  }
  return out.empty() ? L"RenNodeStudio-Setup.exe" : out;
}

}  // namespace

std::string NormalizeVersion(const std::string& raw) {
  std::string s = TrimS(raw);
  if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(s.begin());
  size_t cut = s.find_first_of("-+ ");
  if (cut != std::string::npos) s.resize(cut);
  return s;
}

int CompareSemVer(const std::string& a, const std::string& b) {
  auto va = SplitVersionNums(a);
  auto vb = SplitVersionNums(b);
  size_t n = std::max(va.size(), vb.size());
  for (size_t i = 0; i < n; ++i) {
    int xa = i < va.size() ? va[i] : 0;
    int xb = i < vb.size() ? vb[i] : 0;
    if (xa < xb) return -1;
    if (xa > xb) return 1;
  }
  return 0;
}

bool ParseGithubReleaseJson(const std::string& body, UpdateReleaseInfo& out, std::wstring& error) {
  out = {};
  Json j;
  if (!Json::Parse(body, j) || !j.isObject()) {
    error = tx("릴리스 정보를 해석하지 못했습니다.");
    return false;
  }
  if (j["draft"].asBool()) {
    error = tx("공개된 릴리스가 없습니다.");
    return false;
  }
  out.tag = j["tag_name"].str();
  out.version = NormalizeVersion(out.tag);
  if (out.version.empty()) {
    error = tx("버전 태그를 찾을 수 없습니다.");
    return false;
  }
  out.title = TrimS(j["name"].str());
  if (out.title.empty()) out.title = out.tag;
  out.notes = TrimS(j["body"].str());
  out.htmlUrl = j["html_url"].str();
  if (out.htmlUrl.empty()) out.htmlUrl = Narrow(kGithubReleasesPageUrl);

  // Pick the best Windows installer asset: Setup .exe > any .exe > .zip
  int bestScore = 0;
  for (const Json& a : j["assets"].items()) {
    std::string nm = a["name"].str();
    std::string url = a["browser_download_url"].str();
    if (nm.empty() || url.empty()) continue;
    int score = 0;
    std::string low = LowerAscii(nm);
    if (EndsWithAscii(nm, ".exe") && low.find("setup") != std::string::npos) score = 3;
    else if (EndsWithAscii(nm, ".exe")) score = 2;
    else if (EndsWithAscii(nm, ".zip")) score = 1;
    if (score > bestScore) {
      bestScore = score;
      out.assetName = nm;
      out.downloadUrl = url;
      out.assetSize = a["size"].isNumber() ? static_cast<uint64_t>(std::max(0.0, a["size"].asNumber())) : 0;
    }
  }
  return true;
}

bool CheckGithubLatestRelease(UpdateReleaseInfo& out, std::wstring& error) {
  std::string body;
  if (!HttpGetText(kGithubLatestApiUrl, body, error)) return false;
  return ParseGithubReleaseJson(body, out, error);
}

bool IsAutoUpdateCheckDisabled(const AppPaths& paths) {
  Json cfg = ReadConfig(paths);
  if (const Json* u = cfg.find("update"); u && u->isObject()) {
    return (*u)["autoCheckDisabled"].asBool();
  }
  return false;
}

void SetAutoUpdateCheckDisabled(const AppPaths& paths, bool disabled) {
  Json cfg = ReadConfig(paths);
  Json* u = cfg.find("update");
  if (!u || !u->isObject()) u = &cfg.set("update", Json::Object());
  u->set("autoCheckDisabled", Json::Bool(disabled));
  WriteConfig(paths, cfg);
}

bool ShouldPromptForRelease(const AppPaths& paths, const UpdateReleaseInfo& info) {
  if (info.version.empty()) return false;
  if (IsAutoUpdateCheckDisabled(paths)) return false;
  return CompareSemVer(info.version, kAppVersion) > 0;
}

bool DownloadUpdateInstaller(const UpdateReleaseInfo& info,
                             const std::function<void(uint64_t received, uint64_t total)>& progress,
                             std::wstring& downloadedPath, std::wstring& error) {
  downloadedPath.clear();
  if (info.downloadUrl.empty()) {
    error = tx("이 릴리스에 설치 파일(.exe)이 첨부되어 있지 않습니다.");
    return false;
  }
  wchar_t tmp[MAX_PATH]{};
  DWORD n = GetTempPathW(MAX_PATH, tmp);
  if (!n || n >= MAX_PATH) {
    error = tx("임시 폴더를 찾을 수 없습니다.");
    return false;
  }
  std::wstring dir = std::wstring(tmp) + L"RenNodeStudio-Update";
  SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
  std::wstring dest = dir + L"\\" + SafeFileName(info.assetName);
  if (!HttpDownload(Widen(info.downloadUrl), dest, progress, error)) return false;
  downloadedPath = dest;
  return true;
}
