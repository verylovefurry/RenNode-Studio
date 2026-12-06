#include "SdkInstaller.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>

#include "App.h"
#include "Exporter.h"
#include "Json.h"
#include "Net.h"
#include "Project.h"
#include "Sdk.h"
#include "Utf.h"
#include "Zip.h"

namespace {
const wchar_t kReleasesApi[] = L"https://api.github.com/repos/renpy/renpy/releases?per_page=40";

std::wstring W(const std::string& s) { return Widen(s); }
bool FileExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// /^renpy-(\d+\.\d+(?:\.\d+)?)-sdk\.7z\.exe$/i → version
bool SdkAssetVersion(const std::string& name, std::string& version) {
  std::string lower = name;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
  const std::string pre = "renpy-", post = "-sdk.7z.exe";
  if (lower.size() <= pre.size() + post.size() || lower.rfind(pre, 0) != 0 || lower.compare(lower.size() - post.size(), post.size(), post) != 0) return false;
  std::string v = name.substr(pre.size(), name.size() - pre.size() - post.size());
  int dots = 0;
  bool digit = false;
  for (size_t i = 0; i < v.size(); ++i) {
    if (isdigit(static_cast<unsigned char>(v[i]))) digit = true;
    else if (v[i] == '.' && digit) {
      ++dots;
      digit = false;
    } else return false;
  }
  if (!digit || dots < 1 || dots > 2) return false;
  version = v;
  return true;
}

// SHA-256 of `fileName` from a release's checksums.txt (signed text with md5/sha1/sha256 sections).
bool OfficialSha256(const std::string& checksumsUrl, const std::string& fileName, std::string& sha, std::wstring& error) {
  std::string text;
  if (!HttpGetText(W(checksumsUrl), text, error)) return false;
  sha.clear();
  size_t sec = std::string::npos;
  // the line "# sha256" (alone, trailing spaces allowed)
  for (size_t pos = 0; pos < text.size();) {
    size_t end = text.find('\n', pos);
    std::string line = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
    while (!line.empty() && isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
    if (line == "# sha256") {
      sec = end == std::string::npos ? text.size() : end + 1;
      break;
    }
    if (end == std::string::npos) break;
    pos = end + 1;
  }
  if (sec == std::string::npos) return true;
  for (size_t pos = sec; pos < text.size();) {
    size_t end = text.find('\n', pos);
    std::string line = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
    size_t a = line.find_first_not_of(" \t\r"), b = line.find_last_not_of(" \t\r");
    line = a == std::string::npos ? "" : line.substr(a, b - a + 1);
    if (!line.empty() && line[0] == '#') break;
    size_t sp = line.find_first_of(" \t");
    if (sp == 64) {
      std::string hash = line.substr(0, 64), name = line.substr(line.find_first_not_of(" \t", sp));
      bool hex = std::all_of(hash.begin(), hash.end(), [](unsigned char c) { return isxdigit(c) != 0; });
      if (hex && name == fileName) {
        std::transform(hash.begin(), hash.end(), hash.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
        sha = hash;
        return true;
      }
    }
    if (end == std::string::npos) break;
    pos = end + 1;
  }
  return true;
}

// Folder inside `root` (or `root` itself) that contains renpy.exe.
std::wstring FindSdkRoot(const std::wstring& root) {
  if (FileExists(root + L"\\renpy.exe")) return root;
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
  std::wstring found;
  if (h != INVALID_HANDLE_VALUE) {
    do {
      std::wstring n = fd.cFileName;
      if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n != L"." && n != L".." && FileExists(root + L"\\" + n + L"\\renpy.exe")) {
        found = root + L"\\" + n;
        break;
      }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  return found;
}

bool AssertSupportedSdkFolder(const std::wstring& dir, std::string& version, std::wstring& error) {
  version = SdkVersionAt(dir);
  if (version.empty()) {
    error = tx("선택한 위치에서 Ren'Py SDK(renpy.exe, renpy/vc_version.py)를 찾지 못했습니다.");
    return false;
  }
  if (!IsSupportedRenpyVersion(version)) {
    error = tx("Ren'Py {0}은(는) 지원하지 않는 버전입니다. 지원 버전: {1}", {W(version), SupportedRangeLabel()});
    return false;
  }
  return true;
}

// Extracts an SDK archive into installRoot\renpy-<version>-sdk after checking the version.
bool ExtractSdkArchive(const std::wstring& exe, const std::wstring& installRoot, const InstallProgressFn& progress, std::wstring& sdkPath, std::string& version,
                       std::wstring& error) {
  progress({"extract", "sdk"});
  std::wstring staging = installRoot + L"\\_staging_" + W(Base36Now());
  SHCreateDirectoryExW(nullptr, staging.c_str(), nullptr);
  bool ok = false;
  // 7-Zip self-extracting archives accept -y (no prompts) and -o<dir> (output folder).
  ProcessResult r = RunProcess(exe, {L"-y", L"-o" + staging}, installRoot);
  if (r.code != 0) {
    error = tx("압축 해제에 실패했습니다 (종료 코드 {0}).", {std::to_wstring(r.code)});
  } else {
    std::wstring found = FindSdkRoot(staging);
    if (found.empty()) {
      error = tx("압축을 풀었지만 Ren'Py SDK 폴더를 찾지 못했습니다.");
    } else if (AssertSupportedSdkFolder(found, version, error)) {
      int a, b, c;
      ParseRenpyVersion(version, a, b, c);
      std::wstring target = installRoot + L"\\renpy-" + std::to_wstring(a) + L"." + std::to_wstring(b) + L"." + std::to_wstring(c) + L"-sdk";
      std::wstring backup = target + L".bak";
      bool hadExisting = GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES;
      if (hadExisting) {
        RemoveTree(backup);
        if (!MoveFileExW(target.c_str(), backup.c_str(), 0)) hadExisting = false;
      }
      if (MoveFileExW(found.c_str(), target.c_str(), 0)) {
        if (hadExisting) RemoveTree(backup);
        sdkPath = target;
        ok = true;
      } else {
        if (hadExisting) MoveFileExW(backup.c_str(), target.c_str(), 0);
        error = tx("압축 해제에 실패했습니다 (종료 코드 {0}).", {std::to_wstring(GetLastError())});
      }
    }
  }
  RemoveTree(staging);
  return ok;
}

// After an SDK is installed, its web and Android build support are installed too. A failure there does
// not undo the SDK; the missing parts are returned so the app can offer them again later.
std::vector<std::string> InstallAddonsFor(const std::wstring& sdkPath, const InstallProgressFn& progress, const RenpyRelease* release) {
  std::vector<std::string> missing;
  for (const char* addon : {"web", "rapt"}) {
    std::wstring err;
    if (!InstallSdkAddon(sdkPath, addon, progress, release, err)) missing.push_back(addon);
  }
  return missing;
}

InstallProgressFn Tagged(const InstallProgressFn& progress, const std::string& item) {
  return [progress, item](const SdkInstallProgress& p) {
    SdkInstallProgress q = p;
    q.item = item;
    progress(q);
  };
}

std::function<void(uint64_t, uint64_t)> DownloadReporter(const InstallProgressFn& progress) {
  return [progress](uint64_t got, uint64_t total) {
    SdkInstallProgress p;
    p.phase = "download";
    p.received = got;
    p.total = total;
    p.ratio = total ? static_cast<double>(got) / static_cast<double>(total) : -1;
    progress(p);
  };
}
}  // namespace

std::string SdkFolderVersion(const std::wstring& dir) { return SdkVersionAt(dir); }

std::wstring SdkItemLabel(const std::string& item) {
  if (item == "web") return tx("웹 빌드 도구");
  if (item == "rapt") return tx("안드로이드 빌드 도구");
  return L"Ren'Py SDK";
}

bool ListSupportedReleases(std::vector<RenpyRelease>& out, std::wstring& error) {
  out.clear();
  std::string text;
  if (!HttpGetText(kReleasesApi, text, error)) return false;
  Json raw;
  if (!Json::Parse(text, raw) || !raw.isArray()) {
    error = tx("서버 응답 오류 ({0}): {1}", {L"JSON", kReleasesApi});
    return false;
  }
  for (const Json& r : raw.items()) {
    if (r["prerelease"].asBool() || r["draft"].asBool()) continue;
    const Json* sdk = nullptr;
    const Json* sums = nullptr;
    std::string version;
    for (const Json& a : r["assets"].items()) {
      std::string v;
      if (!sdk && SdkAssetVersion(a["name"].str(), v)) {
        sdk = &a;
        version = v;
      }
      if (a["name"].str() == "checksums.txt") sums = &a;
    }
    if (!sdk || !sums || !IsSupportedRenpyVersion(version)) continue;
    RenpyRelease rel;
    rel.version = version;
    rel.tag = r["tag_name"].str();
    rel.name = r["name"].str().empty() ? "Ren'Py " + version : r["name"].str();
    rel.publishedAt = r["published_at"].str();
    rel.sdkAssetName = (*sdk)["name"].str();
    rel.sdkUrl = (*sdk)["browser_download_url"].str();
    rel.sdkSize = static_cast<uint64_t>((*sdk)["size"].asNumber());
    rel.checksumsUrl = (*sums)["browser_download_url"].str();
    for (const Json& a : r["assets"].items()) {
      if (a["name"].str() == "renpy-" + version + "-web.zip") rel.webSize = static_cast<uint64_t>(a["size"].asNumber());
      if (a["name"].str() == "renpy-" + version + "-rapt.zip") rel.raptSize = static_cast<uint64_t>(a["size"].asNumber());
    }
    out.push_back(rel);
  }
  return true;
}

bool InstallSdkAddon(const std::wstring& sdkPath, const std::string& addon, const InstallProgressFn& progressIn, const RenpyRelease* known, std::wstring& error) {
  InstallProgressFn progress = Tagged(progressIn, addon);
  std::string version = ShortVersion(SdkFolderVersion(sdkPath));
  if (version.empty()) {
    error = tx("연결된 Ren'Py SDK의 버전을 확인할 수 없습니다.");
    return false;
  }
  RenpyRelease release;
  if (known && known->version == version) {
    release = *known;
  } else {
    std::vector<RenpyRelease> all;
    if (!ListSupportedReleases(all, error)) return false;
    auto it = std::find_if(all.begin(), all.end(), [&](const RenpyRelease& r) { return r.version == version; });
    if (it == all.end()) {
      error = tx("Ren'Py {0}의 공식 릴리스를 찾지 못했습니다.", {W(version)});
      return false;
    }
    release = *it;
  }
  std::string fileName = "renpy-" + version + "-" + addon + ".zip";
  std::string url = release.sdkUrl.substr(0, release.sdkUrl.find_last_of('/') + 1) + fileName;
  std::wstring download = sdkPath + L"\\.rennode-" + W(fileName);
  bool ok = false;
  if (HttpDownload(W(url), download, DownloadReporter(progress), error)) {
    progress({"verify", addon});
    std::string expected;
    if (!OfficialSha256(release.checksumsUrl, fileName, expected, error)) {
    } else if (expected.empty()) {
      error = tx("공식 체크섬 목록에서 {0}을(를) 찾지 못해 설치를 중단했습니다.", {W(fileName)});
    } else if (Sha256File(download) != expected) {
      error = tx("내려받은 파일이 공식 파일과 다릅니다(SHA-256 불일치). 다시 시도하세요.");
    } else {
      progress({"extract", addon});
      ZipReader zip;
      std::vector<const ZipReader::Entry*> entries;
      if (zip.open(download))
        for (const auto& e : zip.entries())
          if (!e.isDir && e.name.rfind(addon + "/", 0) == 0 && e.name.find("..") == std::string::npos) entries.push_back(&e);
      if (entries.empty()) {
        error = tx("내려받은 파일에 {0} 폴더가 없습니다.", {W(addon)});
      } else {
        RemoveTree(sdkPath + L"\\" + W(addon));
        ok = true;
        std::vector<uint8_t> data;
        for (size_t i = 0; i < entries.size(); ++i) {
          std::wstring target = sdkPath + L"\\" + W(entries[i]->name);
          std::replace(target.begin(), target.end(), L'/', L'\\');
          SHCreateDirectoryExW(nullptr, target.substr(0, target.find_last_of(L'\\')).c_str(), nullptr);
          if (!zip.read(*entries[i], data)) {
            ok = false;
            error = tx("압축 해제에 실패했습니다 (종료 코드 {0}).", {L"zip"});
            break;
          }
          HANDLE f = CreateFileW(target.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
          DWORD written = 0;
          bool wrote = f != INVALID_HANDLE_VALUE && (data.empty() || WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &written, nullptr));
          if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
          if (!wrote) {
            ok = false;
            error = tx("파일을 복사하지 못했습니다.");
            break;
          }
          if (i % 200 == 0) {
            SdkInstallProgress p{"extract", addon};
            p.ratio = static_cast<double>(i) / static_cast<double>(entries.size());
            progress(p);
          }
        }
        if (!ok) RemoveTree(sdkPath + L"\\" + W(addon));  // never leave half a tool behind
        else progress({"done", addon});
      }
    }
  }
  DeleteFileW(download.c_str());
  return ok;
}

bool InstallRelease(const RenpyRelease& release, const std::wstring& installRoot, const InstallProgressFn& progress, std::wstring& sdkPathOut,
                    std::vector<std::string>& missingAddons, std::wstring& error) {
  SHCreateDirectoryExW(nullptr, installRoot.c_str(), nullptr);
  std::wstring download = installRoot + L"\\" + W(release.sdkAssetName);
  InstallProgressFn sdkProgress = Tagged(progress, "sdk");
  bool ok = false;
  std::string version;
  if (HttpDownload(W(release.sdkUrl), download, DownloadReporter(sdkProgress), error)) {
    sdkProgress({"verify"});
    std::string expected;
    if (!OfficialSha256(release.checksumsUrl, release.sdkAssetName, expected, error)) {
    } else if (expected.empty()) {
      error = tx("공식 체크섬 목록에서 SDK 파일을 찾지 못해 설치를 중단했습니다.");
    } else if (Sha256File(download) != expected) {
      error = tx("내려받은 파일이 공식 파일과 다릅니다(SHA-256 불일치). 다시 시도하세요.");
    } else if (ExtractSdkArchive(download, installRoot, sdkProgress, sdkPathOut, version, error)) {
      DeleteFileW(download.c_str());
      missingAddons = InstallAddonsFor(sdkPathOut, progress, &release);
      sdkProgress({"done"});
      ok = true;
    }
  }
  DeleteFileW(download.c_str());
  return ok;
}

bool InstallFromArchive(const std::wstring& exe, const std::wstring& installRoot, const InstallProgressFn& progress, std::wstring& sdkPathOut, bool& verified,
                        std::vector<std::string>& missingAddons, std::wstring& error) {
  verified = false;
  std::string name = Narrow(exe.substr(exe.find_last_of(L"\\/") + 1));
  std::string fileVersion;
  if (!SdkAssetVersion(name, fileVersion)) {
    error = tx("Ren'Py 공식 SDK 설치 파일(renpy-버전-sdk.7z.exe)을 선택하세요.");
    return false;
  }
  if (!IsSupportedRenpyVersion(fileVersion)) {
    error = tx("Ren'Py {0}은(는) 지원하지 않는 버전입니다. 지원 버전: {1}", {W(fileVersion), SupportedRangeLabel()});
    return false;
  }
  SHCreateDirectoryExW(nullptr, installRoot.c_str(), nullptr);
  progress({"verify", "sdk"});
  std::vector<RenpyRelease> releases;
  std::wstring netError;
  if (ListSupportedReleases(releases, netError)) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    for (const auto& rel : releases) {
      std::string an = rel.sdkAssetName;
      std::transform(an.begin(), an.end(), an.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
      if (an != lower) continue;
      std::string expected;
      if (OfficialSha256(rel.checksumsUrl, rel.sdkAssetName, expected, netError) && !expected.empty()) {
        if (Sha256File(exe) != expected) {
          error = tx("선택한 파일이 공식 Ren'Py 배포 파일과 다릅니다(SHA-256 불일치).");
          return false;
        }
        verified = true;
      }
      break;
    }
  }
  // Offline: the extracted SDK is still version-checked.
  std::string version;
  if (!ExtractSdkArchive(exe, installRoot, Tagged(progress, "sdk"), sdkPathOut, version, error)) return false;
  missingAddons = InstallAddonsFor(sdkPathOut, progress, nullptr);
  progress({"done", "sdk"});
  return true;
}
