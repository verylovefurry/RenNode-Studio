#include "Net.h"

#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>

#include <filesystem>
#include <vector>

#include "App.h"

namespace {
const wchar_t kUserAgent[] = L"RenNodeStudio";

struct Handle {
  HINTERNET h = nullptr;
  ~Handle() {
    if (h) WinHttpCloseHandle(h);
  }
};

// Opens a GET request and waits for the response headers; status is the HTTP status code.
bool Open(const std::wstring& url, Handle& session, Handle& connect, Handle& request, DWORD& status, std::wstring& error) {
  URL_COMPONENTS uc{sizeof uc};
  wchar_t host[256] = {}, path[4096] = {};
  uc.lpszHostName = host;
  uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
  wchar_t extra[2048] = {};
  uc.lpszExtraInfo = extra;
  uc.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
    error = tx("서버 응답 오류 ({0}): {1}", {L"URL", url});
    return false;
  }
  session.h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) session.h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) {
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }
  WinHttpSetTimeouts(session.h, 15000, 15000, 60000, 60000);
  connect.h = WinHttpConnect(session.h, host, uc.nPort, 0);
  std::wstring object = std::wstring(path) + extra;
  request.h = connect.h ? WinHttpOpenRequest(connect.h, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                        : nullptr;
  if (!request.h || !WinHttpSendRequest(request.h, L"Accept: */*\r\n", static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(request.h, nullptr)) {
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }
  DWORD size = sizeof status;
  WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
  if (status != 200) {
    error = tx("서버 응답 오류 ({0}): {1}", {std::to_wstring(status), url});
    return false;
  }
  return true;
}
}  // namespace

bool HttpGetText(const std::wstring& url, std::string& body, std::wstring& error) {
  Handle s, c, r;
  DWORD status = 0;
  if (!Open(url, s, c, r, status, error)) return false;
  body.clear();
  char buf[16384];
  DWORD n = 0;
  while (WinHttpReadData(r.h, buf, sizeof buf, &n) && n) body.append(buf, n);
  return true;
}

bool HttpJsonRequest(const std::wstring& method, const std::wstring& url, const std::string& jsonBody,
                     const std::string& bearerToken, int& statusOut, std::string& responseBody, std::wstring& error) {
  statusOut = 0;
  responseBody.clear();
  URL_COMPONENTS uc{sizeof uc};
  wchar_t host[256] = {}, path[4096] = {}, extra[2048] = {};
  uc.lpszHostName = host;
  uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
  uc.lpszExtraInfo = extra;
  uc.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
    error = tx("서버 주소가 올바르지 않습니다.");
    return false;
  }

  Handle session, connect, request;
  session.h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) session.h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) {
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }
  WinHttpSetTimeouts(session.h, 15000, 15000, 30000, 30000);
  connect.h = WinHttpConnect(session.h, host, uc.nPort, 0);
  std::wstring object = std::wstring(path) + extra;
  request.h = connect.h ? WinHttpOpenRequest(connect.h, method.c_str(), object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                        : nullptr;
  if (!request.h) {
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }

  std::wstring headers = L"Accept: application/json\r\nX-RenNode-Client: desktop\r\n";
  if (!jsonBody.empty() || method == L"POST" || method == L"PUT") {
    headers += L"Content-Type: application/json; charset=utf-8\r\n";
  }
  if (!bearerToken.empty()) {
    std::wstring wtok(bearerToken.begin(), bearerToken.end());
    headers += L"Authorization: Bearer " + wtok + L"\r\n";
  }

  LPVOID bodyPtr = jsonBody.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(jsonBody.data());
  DWORD bodyLen = static_cast<DWORD>(jsonBody.size());
  if (!WinHttpSendRequest(request.h, headers.c_str(), static_cast<DWORD>(headers.size()), bodyPtr, bodyLen, bodyLen, 0) ||
      !WinHttpReceiveResponse(request.h, nullptr)) {
    error = tx("서버에 연결할 수 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }

  DWORD status = 0;
  DWORD size = sizeof status;
  WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
  statusOut = static_cast<int>(status);

  char buf[8192];
  DWORD n = 0;
  while (WinHttpReadData(request.h, buf, sizeof buf, &n) && n) {
    responseBody.append(buf, n);
    if (responseBody.size() > 32 * 1024 * 1024) break;
  }
  return true;
}

bool HttpBinaryUpload(const std::wstring& method, const std::wstring& url, const std::wstring& filePath,
                      const std::string& bearerToken, int& statusOut, std::string& responseBody, std::wstring& error) {
  statusOut = 0;
  responseBody.clear();

  HANDLE hf = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (hf == INVALID_HANDLE_VALUE) {
    error = tx("업로드할 파일을 읽을 수 없습니다.");
    return false;
  }
  LARGE_INTEGER fsz{};
  if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart < 0 || fsz.QuadPart > 50LL * 1024LL * 1024LL) {
    CloseHandle(hf);
    error = tx("파일 크기가 너무 크거나 읽을 수 없습니다.");
    return false;
  }
  std::vector<char> bytes(static_cast<size_t>(fsz.QuadPart));
  DWORD totalRead = 0;
  while (totalRead < bytes.size()) {
    DWORD chunk = 0;
    if (!ReadFile(hf, bytes.data() + totalRead, static_cast<DWORD>(bytes.size() - totalRead), &chunk, nullptr) || chunk == 0) break;
    totalRead += chunk;
  }
  CloseHandle(hf);
  if (totalRead != bytes.size()) {
    error = tx("업로드할 파일을 읽을 수 없습니다.");
    return false;
  }

  URL_COMPONENTS uc{sizeof uc};
  wchar_t host[256] = {}, path[4096] = {}, extra[2048] = {};
  uc.lpszHostName = host;
  uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
  uc.lpszExtraInfo = extra;
  uc.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
    error = tx("서버 주소가 올바르지 않습니다.");
    return false;
  }

  Handle session, connect, request;
  session.h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) session.h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) {
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }
  WinHttpSetTimeouts(session.h, 15000, 15000, 60000, 60000);
  connect.h = WinHttpConnect(session.h, host, uc.nPort, 0);
  std::wstring object = std::wstring(path) + extra;
  request.h = connect.h ? WinHttpOpenRequest(connect.h, method.c_str(), object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                        : nullptr;
  if (!request.h) {
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }

  std::wstring headers = L"Accept: application/json\r\nContent-Type: application/octet-stream\r\nX-RenNode-Client: desktop\r\n";
  if (!bearerToken.empty()) {
    std::wstring wtok(bearerToken.begin(), bearerToken.end());
    headers += L"Authorization: Bearer " + wtok + L"\r\n";
  }

  LPVOID bodyPtr = bytes.empty() ? WINHTTP_NO_REQUEST_DATA : bytes.data();
  DWORD bodyLen = static_cast<DWORD>(bytes.size());
  if (!WinHttpSendRequest(request.h, headers.c_str(), static_cast<DWORD>(headers.size()), bodyPtr, bodyLen, bodyLen, 0) ||
      !WinHttpReceiveResponse(request.h, nullptr)) {
    error = tx("서버에 연결할 수 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }

  DWORD status = 0;
  DWORD size = sizeof status;
  WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
  statusOut = static_cast<int>(status);

  char rbuf[8192];
  DWORD n = 0;
  while (WinHttpReadData(request.h, rbuf, sizeof rbuf, &n) && n) {
    responseBody.append(rbuf, n);
    if (responseBody.size() > 1024 * 1024) break;
  }
  return true;
}

bool HttpBinaryDownload(const std::wstring& url, const std::wstring& destPath, const std::string& bearerToken,
                        int& statusOut, std::wstring& error) {
  statusOut = 0;
  URL_COMPONENTS uc{sizeof uc};
  wchar_t host[256] = {}, path[4096] = {}, extra[2048] = {};
  uc.lpszHostName = host;
  uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
  uc.lpszExtraInfo = extra;
  uc.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
    error = tx("서버 주소가 올바르지 않습니다.");
    return false;
  }

  Handle session, connect, request;
  session.h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) session.h = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) {
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }
  WinHttpSetTimeouts(session.h, 15000, 15000, 60000, 60000);
  connect.h = WinHttpConnect(session.h, host, uc.nPort, 0);
  std::wstring object = std::wstring(path) + extra;
  request.h = connect.h ? WinHttpOpenRequest(connect.h, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                        : nullptr;
  if (!request.h) {
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }

  std::wstring headers = L"Accept: */*\r\nX-RenNode-Client: desktop\r\n";
  if (!bearerToken.empty()) {
    std::wstring wtok(bearerToken.begin(), bearerToken.end());
    headers += L"Authorization: Bearer " + wtok + L"\r\n";
  }

  if (!WinHttpSendRequest(request.h, headers.c_str(), static_cast<DWORD>(headers.size()), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(request.h, nullptr)) {
    error = tx("서버에 연결할 수 없습니다. 인터넷 연결을 확인하세요.");
    return false;
  }

  DWORD status = 0;
  DWORD size = sizeof status;
  WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
  statusOut = static_cast<int>(status);
  if (statusOut < 200 || statusOut >= 300) {
    error = tx("서버 응답 오류 ({0}): {1}", {std::to_wstring(statusOut), url});
    return false;
  }

  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(destPath).parent_path(), ec);
  std::wstring tmp = destPath + L".tmp";
  HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) {
    error = tx("파일을 복사하지 못했습니다.");
    return false;
  }

  char buf[16384];
  DWORD n = 0;
  bool ok = true;
  while (WinHttpReadData(request.h, buf, sizeof buf, &n)) {
    if (!n) break;
    DWORD written = 0;
    if (!WriteFile(f, buf, n, &written, nullptr) || written != n) {
      ok = false;
      error = tx("파일을 복사하지 못했습니다.");
      break;
    }
  }
  CloseHandle(f);
  if (ok) ok = MoveFileExW(tmp.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
  if (!ok) DeleteFileW(tmp.c_str());
  return ok;
}

bool HttpDownload(const std::wstring& url, const std::wstring& dest, const std::function<void(uint64_t, uint64_t)>& progress, std::wstring& error) {
  Handle s, c, r;
  DWORD status = 0;
  if (!Open(url, s, c, r, status, error)) return false;
  uint64_t total = 0;
  wchar_t len[32] = {};
  DWORD lenSize = sizeof len;
  if (WinHttpQueryHeaders(r.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, len, &lenSize, WINHTTP_NO_HEADER_INDEX)) total = _wcstoui64(len, nullptr, 10);
  HANDLE f = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) {
    error = tx("파일을 복사하지 못했습니다.");
    return false;
  }
  std::vector<char> buf(1 << 16);
  uint64_t received = 0;
  ULONGLONG lastEmit = 0;
  bool ok = true;
  for (;;) {
    DWORD n = 0;
    if (!WinHttpReadData(r.h, buf.data(), static_cast<DWORD>(buf.size()), &n)) {
      ok = false;
      error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
      break;
    }
    if (!n) break;
    DWORD written = 0;
    if (!WriteFile(f, buf.data(), n, &written, nullptr) || written != n) {
      ok = false;
      error = tx("파일을 복사하지 못했습니다.");
      break;
    }
    received += n;
    ULONGLONG now = GetTickCount64();
    if (progress && now - lastEmit > 200) {
      lastEmit = now;
      progress(received, total);
    }
  }
  CloseHandle(f);
  if (ok && total && received != total) {
    ok = false;
    error = tx("네트워크 응답이 없습니다. 인터넷 연결을 확인하세요.");
  }
  if (ok && progress) progress(received, total);
  if (!ok) DeleteFileW(dest.c_str());
  return ok;
}

std::string Sha256File(const std::wstring& path) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  std::string hex;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (f == INVALID_HANDLE_VALUE) return hex;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 && BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
    std::vector<unsigned char> buf(1 << 20);
    DWORD n = 0;
    bool ok = true;
    while (ReadFile(f, buf.data(), static_cast<DWORD>(buf.size()), &n, nullptr) && n)
      if (BCryptHashData(hash, buf.data(), n, 0) != 0) {
        ok = false;
        break;
      }
    unsigned char digest[32];
    if (ok && BCryptFinishHash(hash, digest, sizeof digest, 0) == 0) {
      static const char* d = "0123456789abcdef";
      for (unsigned char b : digest) {
        hex += d[b >> 4];
        hex += d[b & 15];
      }
    }
  }
  if (hash) BCryptDestroyHash(hash);
  if (alg) BCryptCloseAlgorithmProvider(alg, 0);
  CloseHandle(f);
  return hex;
}
