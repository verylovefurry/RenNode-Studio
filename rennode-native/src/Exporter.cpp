#include "Exporter.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>

#include "App.h"
#include "Js.h"
#include "RenpyCompiler.h"
#include "SystemMessages.h"
#include "Utf.h"
#include "Watermark.h"

namespace {
bool FileExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool DirExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
void MakeDirs(const std::wstring& dir) { SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr); }
std::wstring ParentOf(const std::wstring& p) { return p.substr(0, p.find_last_of(L"\\/")); }
std::wstring Lower(std::wstring s) {
  CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
  return s;
}

// (isDir && (rel === 'cache' || rel.endsWith('/cache') || rel === 'saves')) || (!isDir && /\.(rpyc|rpymc|rpyb)$/i.test(rel))
bool IsCompiledOrCache(const std::wstring& rel, bool isDir) {
  if (isDir) return rel == L"cache" || (rel.size() >= 6 && rel.compare(rel.size() - 6, 6, L"/cache") == 0) || rel == L"saves";
  std::wstring l = Lower(rel);
  auto ends = [&](const wchar_t* e) {
    size_t n = wcslen(e);
    return l.size() >= n && l.compare(l.size() - n, n, e) == 0;
  };
  return ends(L".rpyc") || ends(L".rpymc") || ends(L".rpyb");
}
bool SkipTemplate(const std::wstring& rel, bool isDir) {
  // Files of the SDK gui/game template that only make sense inside the launcher.
  return IsCompiledOrCache(rel, isDir) || rel == L"script.rpy" || rel == L"testcases.rpy" || rel == L"guisupport.rpy";
}

// Resolves `rel` inside `root`, refusing paths that escape it.
bool ResolveInside(const std::wstring& root, const std::string& rel, std::wstring& out) {
  std::wstring r = Widen(rel);
  std::replace(r.begin(), r.end(), L'/', L'\\');
  std::vector<std::wstring> parts;
  size_t start = 0;
  while (start <= r.size()) {
    size_t sep = r.find(L'\\', start);
    std::wstring part = r.substr(start, sep == std::wstring::npos ? std::wstring::npos : sep - start);
    if (part == L"..") {
      if (parts.empty()) return false;
      parts.pop_back();
    } else if (!part.empty() && part != L".") {
      if (part.find(L':') != std::wstring::npos) return false;
      parts.push_back(part);
    }
    if (sep == std::wstring::npos) break;
    start = sep + 1;
  }
  if (parts.empty() || (!r.empty() && r[0] == L'\\')) return false;
  out = root;
  for (const auto& p : parts) out += L"\\" + p;
  return true;
}

// Line-based helpers standing in for the exporter's single-line regular expressions. JavaScript's
// "." stops at \r and \n, so a match runs to the end of the line without its line break.
size_t LineEnd(const std::string& s, size_t from) {
  size_t e = s.find_first_of("\r\n", from);
  return e == std::string::npos ? s.size() : e;
}

// First "<prefix>.*" (not anchored), replaced by `line`.
bool ReplaceFirstFrom(std::string& s, const std::string& prefix, const std::string& line) {
  size_t i = s.find(prefix);
  if (i == std::string::npos) return false;
  s.replace(i, LineEnd(s, i) - i, line);
  return true;
}

void ReplaceAll(std::string& s, const std::string& from, const std::string& to) {
  for (size_t i = s.find(from); i != std::string::npos; i = s.find(from, i + to.size())) s.replace(i, from.size(), to);
}

// /^define\s+NAME\s*=.*$/m
bool FindDefine(const std::string& s, const std::string& name, size_t& begin, size_t& end) {
  size_t pos = 0;
  while (pos <= s.size()) {
    size_t e = LineEnd(s, pos);
    std::string line = s.substr(pos, e - pos);
    if (line.rfind("define", 0) == 0 && line.size() > 6 && isspace(static_cast<unsigned char>(line[6]))) {
      size_t i = 6;
      while (i < line.size() && isspace(static_cast<unsigned char>(line[i]))) ++i;
      if (line.compare(i, name.size(), name) == 0) {
        i += name.size();
        while (i < line.size() && isspace(static_cast<unsigned char>(line[i]))) ++i;
        if (i < line.size() && line[i] == '=') {
          begin = pos;
          end = e;
          return true;
        }
      }
    }
    if (e >= s.size()) break;
    pos = e + 1;  // ^ also matches after \r in multiline mode
  }
  return false;
}

std::string ReplaceOrAppendDefine(std::string source, const std::string& name, const std::string& value) {
  std::string line = "define " + name + " = " + Quote(value);
  size_t b, e;
  if (FindDefine(source, name, b, e)) {
    source.replace(b, e - b, line);
    return source;
  }
  return TrimEnd(source) + "\n\n# RenNode Studio 폰트 설정\n" + line + "\n";  // source.replace(/\s*$/, '')
}

// /gui\.init\(\s*\d+\s*,\s*\d+\s*\)/ — first match
void ReplaceGuiInit(std::string& s, int w, int h) {
  for (size_t i = s.find("gui.init("); i != std::string::npos; i = s.find("gui.init(", i + 1)) {
    size_t j = i + 9;
    auto spaces = [&] {
      while (j < s.size() && isspace(static_cast<unsigned char>(s[j]))) ++j;
    };
    auto digits = [&] {
      size_t st = j;
      while (j < s.size() && isdigit(static_cast<unsigned char>(s[j]))) ++j;
      return j > st;
    };
    spaces();
    if (!digits()) continue;
    spaces();
    if (j >= s.size() || s[j] != ',') continue;
    ++j;
    spaces();
    if (!digits()) continue;
    spaces();
    if (j >= s.size() || s[j] != ')') continue;
    s.replace(i, j + 1 - i, "gui.init(" + std::to_string(w) + ", " + std::to_string(h) + ")");
    return;
  }
}

// fs.readFileSync(p, 'utf-8') keeps a byte-order mark (as U+FEFF), and writing the text back keeps it.
bool ReadTextKeepBom(const std::wstring& path, std::string& out) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER size{};
  GetFileSizeEx(h, &size);
  out.assign(static_cast<size_t>(size.QuadPart), '\0');
  DWORD read = 0;
  BOOL ok = out.empty() || ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &read, nullptr);
  CloseHandle(h);
  if (!ok) return false;
  out.resize(read);
  return true;
}

std::string KeepChars(const std::string& s, const char* extra) {
  std::string out;
  for (char c : s)
    if (isalnum(static_cast<unsigned char>(c)) || strchr(extra, c)) out += c;
  return out;
}
}  // namespace

// ---------------------------------------------------------------------------------------------------
// fsUtils

void CopyDirRecursive(const std::wstring& src, const std::wstring& dest, bool (*skip)(const std::wstring&, bool), bool keepExisting, const std::wstring& rel) {
  if (!DirExists(src)) return;
  MakeDirs(dest);
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((src + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    std::wstring name = fd.cFileName;
    if (name == L"." || name == L"..") continue;
    std::wstring relPath = rel.empty() ? name : rel + L"/" + name;
    bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (skip && skip(relPath, isDir)) continue;
    if (isDir) CopyDirRecursive(src + L"\\" + name, dest + L"\\" + name, skip, keepExisting, relPath);
    else if (!(keepExisting && FileExists(dest + L"\\" + name))) CopyFileW((src + L"\\" + name).c_str(), (dest + L"\\" + name).c_str(), FALSE);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
}

std::vector<std::wstring> ListFilesRecursive(const std::wstring& dir, const std::wstring& rel) {
  std::vector<std::wstring> out;
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return out;
  do {
    std::wstring name = fd.cFileName;
    if (name == L"." || name == L"..") continue;
    std::wstring relPath = rel.empty() ? name : rel + L"/" + name;
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      auto sub = ListFilesRecursive(dir + L"\\" + name, relPath);
      out.insert(out.end(), sub.begin(), sub.end());
    } else {
      out.push_back(relPath);
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return out;
}

void RemoveTree(const std::wstring& path) {
  DWORD a = GetFileAttributesW(path.c_str());
  if (a == INVALID_FILE_ATTRIBUTES) return;
  if (!(a & FILE_ATTRIBUTE_DIRECTORY)) {
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(path.c_str());
    return;
  }
  if (a & FILE_ATTRIBUTE_REPARSE_POINT) {
    RemoveDirectoryW(path.c_str());
    return;
  }
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((path + L"\\*").c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      std::wstring name = fd.cFileName;
      if (name != L"." && name != L"..") RemoveTree(path + L"\\" + name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  RemoveDirectoryW(path.c_str());
}

void EmptyDirExcept(const std::wstring& dir, const std::vector<std::wstring>& keep) {
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  std::vector<std::wstring> doomed;
  do {
    std::wstring name = fd.cFileName;
    if (name == L"." || name == L".." || std::find(keep.begin(), keep.end(), name) != keep.end()) continue;
    doomed.push_back(dir + L"\\" + name);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  for (const auto& d : doomed) RemoveTree(d);
}

// ---------------------------------------------------------------------------------------------------
// Export

bool ExportRenpyProjectFolder(const Json& project, const std::wstring& projectDir, const RenpySdkInfo& sdk, ExportResult& out, std::wstring& error,
                              bool paidLicense) {
  JV p(project);
  out = {};
  out.exportDir = projectDir + L"\\exported\\renpy-game";
  out.gameDir = out.exportDir + L"\\game";
  const std::wstring& gameDir = out.gameDir;
  MakeDirs(gameDir);
  EmptyDirExcept(gameDir, {L"saves"});

  std::wstring rawGameDir = projectDir + L"\\game";
  bool hasOwnGuiCode = FileExists(rawGameDir + L"\\gui.rpy");

  if (sdk.found && !hasOwnGuiCode) {
    // Base GUI code from the SDK template; its script.rpy is replaced by the chapter files.
    CopyDirRecursive(sdk.sdkPath + L"\\gui\\game", gameDir, SkipTemplate);
    // guisupport.rpy (skipped) imports the launcher's gui7 package; gui.rpy still needs gui.scale().
    double h = p["settings"]["resolutionHeight"].truthy() ? p["settings"]["resolutionHeight"].num() : 720;
    WriteFileUtf8(gameDir + L"\\rennode_guisupport.rpy", "# RenNode Studio — gui.scale() for the SDK GUI template (base 1280x720)\n"
                                                         "init -100 python in gui:\n"
                                                         "    def scale(n):\n"
                                                         "        return int(round(n * " +
                                                             ToFixed(h / 720, 6) + "))\n");
    CopyDirRecursive(sdk.sdkPath + L"\\tutorial\\game\\gui", gameDir + L"\\gui", IsCompiledOrCache);
    out.filesWritten.push_back(tx("game/*.rpy (SDK gui 템플릿)"));
    out.filesWritten.push_back(L"game/gui/** (tutorial/game/gui)");
  }

  std::wstring srcAssets = projectDir + L"\\assets";
  if (DirExists(srcAssets)) {
    // Same names the compiled scripts use (non-ASCII names become ASCII inside the game).
    for (const auto& rel : ListFilesRecursive(srcAssets)) {
      std::wstring target;
      if (!ResolveInside(gameDir, ToGameAssetPath("assets/" + Narrow(rel)), target)) continue;
      MakeDirs(ParentOf(target));
      std::wstring src = srcAssets + L"\\" + rel;
      std::replace(src.begin(), src.end(), L'/', L'\\');
      CopyFileW(src.c_str(), target.c_str(), FALSE);
    }
    out.filesWritten.push_back(L"game/assets/**");
  }
  if (DirExists(rawGameDir)) {
    CopyDirRecursive(rawGameDir, gameDir, IsCompiledOrCache);
    out.filesWritten.push_back(tx("game/** (가져온 원본 파일)"));
  }

  // The SDK Korean font ships with every export: studio GUI labels and builtin:korean refer to it.
  std::wstring krFont = sdk.found ? sdk.sdkPath + L"\\sdk-fonts\\SourceHanSansLite.ttf" : L"";
  if (!krFont.empty() && FileExists(krFont) && !FileExists(gameDir + L"\\fonts\\SourceHanSansLite.ttf")) {
    MakeDirs(gameDir + L"\\fonts");
    CopyFileW(krFont.c_str(), (gameDir + L"\\fonts\\SourceHanSansLite.ttf").c_str(), FALSE);
    out.filesWritten.push_back(L"game/fonts/SourceHanSansLite.ttf");
  }

  CompiledRenpyBundle compiled = CompileProjectToRenpy(project);

  std::wstring guiPath = gameDir + L"\\gui.rpy";
  std::string gui;
  if (ReadTextKeepBom(guiPath, gui)) {
    if (!hasOwnGuiCode) {
      int w = p["settings"]["resolutionWidth"].truthy() ? static_cast<int>(p["settings"]["resolutionWidth"].num()) : 1280;
      int h = p["settings"]["resolutionHeight"].truthy() ? static_cast<int>(p["settings"]["resolutionHeight"].num()) : 720;
      ReplaceGuiInit(gui, w, h);
      if (sdk.hasKoreanFont) ReplaceAll(gui, "\"DejaVuSans.ttf\"", "\"fonts/SourceHanSansLite.ttf\"");
      ReplaceAll(gui, "\"gui/main_menu.png\"", "\"gui/main_menu.jpg\"");
      ReplaceAll(gui, "\"gui/game_menu.png\"", "\"gui/overlay/game_menu.png\"");
    }
    const FontPatch& fp = compiled.fontPatch;
    if (fp.textFont && !fp.textFont->empty()) gui = ReplaceOrAppendDefine(gui, "gui.text_font", *fp.textFont);
    if (fp.nameFont && !fp.nameFont->empty()) gui = ReplaceOrAppendDefine(gui, "gui.name_text_font", *fp.nameFont);
    if (fp.interfaceFont && !fp.interfaceFont->empty()) gui = ReplaceOrAppendDefine(gui, "gui.interface_text_font", *fp.interfaceFont);
    WriteFileUtf8(guiPath, gui);
    out.filesWritten.push_back(L"game/gui.rpy");
  }

  std::wstring optPath = gameDir + L"\\options.rpy";
  std::string opt;
  if (ReadTextKeepBom(optPath, opt)) {
    std::string buildName = KeepChars(p["settings"]["buildName"].truthy() ? p["settings"]["buildName"].str() : "RenNodeGame", "_-");
    if (buildName.empty()) buildName = "RenNodeGame";
    std::string version = KeepChars(p["settings"]["version"].truthy() ? p["settings"]["version"].str() : "1.0.0", "._-");
    if (version.empty()) version = "1.0";
    std::string title = p["settings"]["gameTitle"].truthy() ? p["settings"]["gameTitle"].str() : p["name"].str();
    double cps = p["settings"]["defaultTextCps"].truthy() ? p["settings"]["defaultTextCps"].num() : 36;
    ReplaceFirstFrom(opt, "define config.name = ", "define config.name = _(" + Quote(title) + ")");
    ReplaceFirstFrom(opt, "define config.version = ", "define config.version = " + Quote(version));
    ReplaceFirstFrom(opt, "define build.name = ", "define build.name = " + Quote(buildName));
    ReplaceFirstFrom(opt, "define config.save_directory = ", "define config.save_directory = " + Quote(buildName + "-save"));
    ReplaceFirstFrom(opt, "default preferences.text_cps = ", "default preferences.text_cps = " + NumStr(Round(cps)));
    WriteFileUtf8(optPath, opt);
    out.filesWritten.push_back(L"game/options.rpy");
  }

  std::vector<std::pair<std::string, const std::string*>> writes;
  for (const auto& f : compiled.scriptFiles) writes.push_back({f.fileName, &f.content});
  writes.push_back({"rennode_characters.rpy", &compiled.charactersRpy});
  writes.push_back({"rennode_transforms.rpy", &compiled.transformsRpy});
  if (compiled.uiPresetsRpy) writes.push_back({"rennode_ui.rpy", &*compiled.uiPresetsRpy});
  writes.push_back({"rennode_plugins.rpy", &compiled.pluginsRpy});
  for (const auto& [name, content] : writes) {
    std::wstring target;
    if (!ResolveInside(gameDir, name, target)) {
      error = tx("잘못된 스크립트 파일 경로입니다: {0}", {Widen(name)});
      return false;
    }
    MakeDirs(ParentOf(target));
    WriteFileUtf8(target, *content);
    out.filesWritten.push_back(L"game/" + Widen(name));
    // Some games (Ren'Py's tutorial) restore foo.rpy from a pristine foo.rpym copy at start-up.
    std::wstring lower = Lower(target);
    if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, L".rpy") == 0) {
      std::wstring twin = target.substr(0, target.size() - 4) + L".rpym";
      if (FileExists(twin)) {
        WriteFileUtf8(twin, *content);
        out.filesWritten.push_back(L"game/" + Widen(name) + L"m");
      }
    }
  }

  // Localized & user-customized Ren'Py system confirmation prompts + Yes/No buttons.
  {
    std::string sysMsgRpy = CompileSystemMessagesRpy(project, CurrentLanguage());
    WriteFileUtf8(gameDir + L"\\rennode_system_messages.rpy", sysMsgRpy);
    out.filesWritten.push_back(L"game/rennode_system_messages.rpy");
  }

  // Embed multi-layer Free Edition watermark & forensic attribution only for Free / unlicensed exports.
  if (!paidLicense) {
    ApplyFreeEditionWatermark(gameDir, project, out.filesWritten, error);
  }
  return true;
}
