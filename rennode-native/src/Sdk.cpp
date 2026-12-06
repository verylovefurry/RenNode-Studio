#include "Sdk.h"

#include <shlobj.h>

#include <algorithm>
#include <thread>

#include "Utf.h"

namespace {
struct Version {
  int a = 0, b = 0, c = 0;
};

// "8.6.1.26111705", "8.6.1" or "renpy-8.6.1-sdk.7z.exe" → 8.6.1 (/(\d+)\.(\d+)(?:\.(\d+))?/)
bool ParseVersion(const std::string& s, Version& v) {
  for (size_t i = 0; i < s.size(); ++i) {
    if (!isdigit(static_cast<unsigned char>(s[i]))) continue;
    size_t j = i;
    int a = 0;
    while (j < s.size() && isdigit(static_cast<unsigned char>(s[j]))) a = a * 10 + (s[j++] - '0');
    if (j + 1 < s.size() && s[j] == '.' && isdigit(static_cast<unsigned char>(s[j + 1]))) {
      ++j;
      int b = 0;
      while (j < s.size() && isdigit(static_cast<unsigned char>(s[j]))) b = b * 10 + (s[j++] - '0');
      int c = 0;
      if (j + 1 < s.size() && s[j] == '.' && isdigit(static_cast<unsigned char>(s[j + 1]))) {
        ++j;
        while (j < s.size() && isdigit(static_cast<unsigned char>(s[j]))) c = c * 10 + (s[j++] - '0');
      }
      v = {a, b, c};
      return true;
    }
    i = j;
  }
  return false;
}
int Compare(const Version& x, const Version& y) {
  if (x.a != y.a) return x.a - y.a;
  if (x.b != y.b) return x.b - y.b;
  return x.c - y.c;
}
const Version kMin{8, 3, 0}, kBelow{8, 7, 0};

bool FileExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool DirExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
std::wstring TrimW(const std::wstring& s) {
  size_t a = s.find_first_not_of(L" \t\r\n");
  if (a == std::wstring::npos) return L"";
  return s.substr(a, s.find_last_not_of(L" \t\r\n") - a + 1);
}

// Command-line quoting understood by CommandLineToArgvW / the MS C runtime.
std::wstring Quote(const std::wstring& arg) {
  if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) return arg;
  std::wstring out = L"\"";
  size_t backslashes = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') {
      ++backslashes;
      continue;
    }
    if (c == L'"') out.append(backslashes * 2 + 1, L'\\');
    else out.append(backslashes, L'\\');
    backslashes = 0;
    out += c;
  }
  out.append(backslashes * 2, L'\\');
  return out + L"\"";
}

std::wstring CommandLine(const std::wstring& exe, const std::vector<std::wstring>& args) {
  std::wstring cmd = Quote(exe);
  for (const auto& a : args) cmd += L" " + Quote(a);
  return cmd;
}

// Current environment plus PYTHONIOENCODING=utf-8, as a CreateProcess environment block.
std::wstring EnvironmentWithUtf8() {
  std::wstring block;
  LPWCH env = GetEnvironmentStringsW();
  for (LPWCH p = env; *p; p += wcslen(p) + 1) {
    if (_wcsnicmp(p, L"PYTHONIOENCODING=", 17) == 0) continue;
    block.append(p).push_back(L'\0');
  }
  FreeEnvironmentStringsW(env);
  block.append(L"PYTHONIOENCODING=utf-8").push_back(L'\0');
  block.push_back(L'\0');
  return block;
}

// SDK console python so lint/build output is captured; falls back to renpy.exe.
void CliRunner(const std::wstring& sdkPath, std::wstring& exe, std::vector<std::wstring>& prefix) {
  std::wstring py = sdkPath + L"\\lib\\py3-windows-x86_64\\python.exe", script = sdkPath + L"\\renpy.py";
  if (FileExists(py) && FileExists(script)) {
    exe = py;
    prefix = {script};
  } else {
    exe = sdkPath + L"\\renpy.exe";
    prefix.clear();
  }
}

std::string TrimA(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
}  // namespace

bool IsSupportedRenpyVersion(const std::string& text) {
  Version v;
  return ParseVersion(text, v) && Compare(v, kMin) >= 0 && Compare(v, kBelow) < 0;
}

std::wstring SupportedRangeLabel() { return L"8.3.0 ~ 8.6.x"; }

bool ParseRenpyVersion(const std::string& text, int& major, int& minor, int& patch) {
  Version v;
  if (!ParseVersion(text, v)) return false;
  major = v.a;
  minor = v.b;
  patch = v.c;
  return true;
}

std::string ShortVersion(const std::string& text) {
  Version v;
  if (!ParseVersion(text, v)) return text;
  return std::to_string(v.a) + "." + std::to_string(v.b) + "." + std::to_string(v.c);
}

std::string VcVersion(const std::wstring& dir) {
  std::string version, text;
  if (ReadFileUtf8(dir + L"\\renpy\\vc_version.py", text)) {
    // ^version\s*=\s*['"]([^'"]+)['"]  (multiline)
    size_t pos = 0;
    while (pos < text.size()) {
      size_t end = text.find('\n', pos);
      std::string line = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
      if (line.rfind("version", 0) == 0) {
        size_t i = 7;
        while (i < line.size() && isspace(static_cast<unsigned char>(line[i]))) ++i;
        if (i < line.size() && line[i] == '=') {
          ++i;
          while (i < line.size() && isspace(static_cast<unsigned char>(line[i]))) ++i;
          if (i < line.size() && (line[i] == '\'' || line[i] == '"')) {
            size_t close = line.find_first_of("'\"", i + 1);
            if (close != std::string::npos && close > i + 1) return line.substr(i + 1, close - i - 1);
          }
        }
      }
      if (end == std::string::npos) break;
      pos = end + 1;
    }
  }
  return version;
}

std::string SdkVersionAt(const std::wstring& dir) { return FileExists(dir + L"\\renpy.exe") ? VcVersion(dir) : ""; }

RenpySdkInfo DetectRenpySdk(const std::wstring& customPath, const std::wstring& rememberedPath, const std::wstring& workspaceRoot) {
  std::vector<std::wstring> candidates;
  std::wstring custom = TrimW(customPath), remembered = TrimW(rememberedPath);
  if (!custom.empty()) candidates.push_back(custom);
  if (!remembered.empty()) candidates.push_back(remembered);
  if (!workspaceRoot.empty()) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((workspaceRoot + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
      do {
        std::wstring name = fd.cFileName, lower = name;
        CharLowerBuffW(lower.data(), static_cast<DWORD>(lower.size()));
        if (lower.find(L"renpy") != std::wstring::npos && lower.find(L"sdk") != std::wstring::npos) candidates.push_back(workspaceRoot + L"\\" + name);
      } while (FindNextFileW(h, &fd));
      FindClose(h);
    }
  }
  std::wstring problem;
  for (const auto& dir : candidates) {
    if (!FileExists(dir + L"\\renpy.exe")) {
      if (problem.empty() && (dir == custom || dir == remembered)) problem = tx("SDK 폴더를 찾을 수 없습니다: {0}", {dir});
      continue;
    }
    std::string version = VcVersion(dir);
    if (!IsSupportedRenpyVersion(version)) {
      if (problem.empty())
        problem = tx("Ren'Py {0}은(는) 지원하지 않습니다. 지원 버전: {1}", {version.empty() ? tx("(버전 알 수 없음)") : Widen(version), SupportedRangeLabel()});
      continue;
    }
    RenpySdkInfo info;
    info.found = true;
    info.sdkPath = dir;
    info.version = version;
    info.hasWebDlc = DirExists(dir + L"\\web");
    info.hasAndroidDlc = DirExists(dir + L"\\rapt");
    info.hasKoreanFont = FileExists(dir + L"\\sdk-fonts\\SourceHanSansLite.ttf");
    info.hasTutorialGui = FileExists(dir + L"\\tutorial\\game\\gui\\textbox.png");
    return info;
  }
  RenpySdkInfo none;
  none.sdkPath = !custom.empty() ? custom : remembered;
  none.problem = problem;
  return none;
}

void WriteConfig(const AppPaths& paths, const Json& cfg) {
  CreateDirectoryW(paths.configDir.c_str(), nullptr);
  WriteFileUtf8(paths.configDir + L"\\studio-config.json", cfg.Dump(2));
}

RenpySdkInfo CurrentSdk(const AppPaths& paths) {
  Json cfg = ReadConfig(paths);
  std::wstring remembered = Widen(cfg["sdkPath"].str());
  bool search = !paths.workspaceRoot.empty() && !cfg["sdkUnlinked"].asBool() && remembered.empty();
  RenpySdkInfo info = DetectRenpySdk(L"", remembered, search ? paths.workspaceRoot : L"");
  if (info.found && info.sdkPath != remembered) {
    cfg.set("sdkPath", Json::String(Narrow(info.sdkPath)));
    cfg.set("sdkUnlinked", Json::Bool(false));
    WriteConfig(paths, cfg);
  }
  return info;
}

RenpySdkInfo LinkSdk(const AppPaths& paths, const std::wstring& dir) {
  Json cfg = ReadConfig(paths);
  cfg.set("sdkPath", Json::String(Narrow(dir)));
  cfg.set("sdkUnlinked", Json::Bool(false));
  WriteConfig(paths, cfg);
  return CurrentSdk(paths);
}

void UnlinkSdk(const AppPaths& paths) {
  Json cfg = ReadConfig(paths);
  cfg.set("sdkPath", Json::String(""));
  cfg.set("sdkUnlinked", Json::Bool(true));
  WriteConfig(paths, cfg);
}

// ---------------------------------------------------------------------------------------------------
// Processes

ProcessResult RunProcess(const std::wstring& exe, const std::vector<std::wstring>& args, const std::wstring& cwd) {
  ProcessResult result;
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
  HANDLE outRead = nullptr, outWrite = nullptr, errRead = nullptr, errWrite = nullptr;
  if (!CreatePipe(&outRead, &outWrite, &sa, 0) || !CreatePipe(&errRead, &errWrite, &sa, 0)) {
    result.code = -1;
    result.stderrText = "CreatePipe failed";
    return result;
  }
  SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW si{sizeof si};
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdOutput = outWrite;
  si.hStdError = errWrite;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  PROCESS_INFORMATION pi{};
  std::wstring cmd = CommandLine(exe, args);
  std::wstring env = EnvironmentWithUtf8();
  BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, env.data(),
                           cwd.empty() ? nullptr : cwd.c_str(), &si, &pi);
  CloseHandle(outWrite);
  CloseHandle(errWrite);
  if (!ok) {
    result.code = -1;
    result.stderrText = Narrow(tx("실행하지 못했습니다: {0}", {exe}));
    CloseHandle(outRead);
    CloseHandle(errRead);
    return result;
  }
  // Read both pipes on separate threads so neither fills up and blocks the child.
  auto drain = [](HANDLE h, std::string& sink) {
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(h, buf, sizeof buf, &n, nullptr) && n) sink.append(buf, n);
  };
  std::thread errThread(drain, errRead, std::ref(result.stderrText));
  drain(outRead, result.stdoutText);
  errThread.join();
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  result.code = static_cast<int>(code);
  CloseHandle(pi.hProcess);
  CloseHandle(pi.hThread);
  CloseHandle(outRead);
  CloseHandle(errRead);
  return result;
}

void StartDetached(const std::wstring& exe, const std::vector<std::wstring>& args, const std::wstring& cwd) {
  STARTUPINFOW si{sizeof si};
  PROCESS_INFORMATION pi{};
  std::wstring cmd = CommandLine(exe, args);
  if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr, cwd.c_str(), &si, &pi)) {
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
  }
}

ProcessResult RunRenpyLint(const std::wstring& sdkPath, const std::wstring& exportDir) {
  std::wstring exe;
  std::vector<std::wstring> args;
  CliRunner(sdkPath, exe, args);
  args.push_back(exportDir);
  args.push_back(L"lint");
  return RunProcess(exe, args, sdkPath);
}

void LaunchRenpyGame(const std::wstring& sdkPath, const std::wstring& exportDir) { StartDetached(sdkPath + L"\\renpy.exe", {exportDir}, sdkPath); }

void LaunchRenpyLauncher(const std::wstring& sdkPath) { StartDetached(sdkPath + L"\\renpy.exe", {}, sdkPath); }

BuildResult BuildRenpyPlatforms(const std::wstring& sdkPath, const std::wstring& exportDir, const std::wstring& destDir, const std::vector<std::string>& platforms) {
  BuildResult r;
  SHCreateDirectoryExW(nullptr, destDir.c_str(), nullptr);
  r.outputDir = destDir;
  std::wstring exe;
  std::vector<std::wstring> prefix;
  CliRunner(sdkPath, exe, prefix);
  auto run = [&](const std::vector<std::wstring>& args) {
    std::wstring shown = L"> renpy";
    for (const auto& a : args) shown += L" " + a;
    r.logs.push_back(Narrow(shown));
    std::vector<std::wstring> all = prefix;
    all.insert(all.end(), args.begin(), args.end());
    ProcessResult res = RunProcess(exe, all, sdkPath);
    if (!TrimA(res.stdoutText).empty()) r.logs.push_back(TrimA(res.stdoutText));
    if (!TrimA(res.stderrText).empty()) r.logs.push_back(TrimA(res.stderrText));
    if (res.code != 0) r.success = false;
  };
  std::vector<std::wstring> desktop;
  for (const auto& p : platforms)
    if (p == "win" || p == "mac" || p == "linux" || p == "pc" || p == "market") desktop.push_back(Widen(p));
  if (!desktop.empty()) {
    std::vector<std::wstring> args{L"launcher", L"distribute", L"--no-update", L"--destination", destDir};
    for (const auto& pkg : desktop) {
      args.push_back(L"--package");
      args.push_back(pkg);
    }
    args.push_back(exportDir);
    run(args);
  }
  if (std::find(platforms.begin(), platforms.end(), "web") != platforms.end()) run({L"launcher", L"web_build", L"--destination", destDir + L"\\web", exportDir});
  if (std::find(platforms.begin(), platforms.end(), "android") != platforms.end()) run({L"launcher", L"android_build", L"--destination", destDir, exportDir});
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((destDir + L"\\*").c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      std::wstring n = fd.cFileName;
      if (n != L"." && n != L"..") r.artifacts.push_back(n);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  return r;
}

// ---------------------------------------------------------------------------------------------------
// Background tasks

void RunInBackground(HWND window, std::function<std::function<void()>()> work) {
  std::thread([window, work = std::move(work)] {
    auto* done = new std::function<void()>(work());
    if (!IsWindow(window) || !PostMessageW(window, kTaskDoneMessage, 0, reinterpret_cast<LPARAM>(done))) delete done;
  }).detach();
}

void PostToUi(HWND window, std::function<void()> fn) {
  auto* job = new std::function<void()>(std::move(fn));
  if (!IsWindow(window) || !PostMessageW(window, kTaskDoneMessage, 0, reinterpret_cast<LPARAM>(job))) delete job;
}

void FinishBackgroundTask(LPARAM lp) {
  auto* done = reinterpret_cast<std::function<void()>*>(lp);
  if (done) {
    if (*done) (*done)();
    delete done;
  }
}

void DrainBackgroundTasks(HWND window) {
  MSG m;
  while (PeekMessageW(&m, window, kTaskDoneMessage, kTaskDoneMessage, PM_REMOVE)) {
    delete reinterpret_cast<std::function<void()>*>(m.lParam);
  }
}
