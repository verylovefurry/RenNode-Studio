#include "Importer.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "App.h"
#include "Exporter.h"
#include "Js.h"
#include "ProjectDefaults.h"
#include "RenpyCompiler.h"
#include "RenpyParser.h"
#include "Utf.h"

namespace {
std::wstring W(const std::string& s) { return Widen(s); }
Json S(const std::string& v) { return Json::String(v); }
Json N(double v) { return Json::Number(v); }
Json B(bool v) { return Json::Bool(v); }
Json Obj(std::initializer_list<std::pair<const char*, Json>> kv) {
  Json o = Json::Object();
  for (const auto& p : kv) o.set(p.first, p.second);
  return o;
}
Json Arr(std::initializer_list<Json> items) {
  Json a = Json::Array();
  for (const auto& i : items) a.push(i);
  return a;
}

bool FileExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool DirExists(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
std::wstring ToBack(std::wstring s) {
  std::replace(s.begin(), s.end(), L'/', L'\\');
  return s;
}
std::string BaseName(const std::string& rel) {
  size_t s = rel.find_last_of("/\\");
  return s == std::string::npos ? rel : rel.substr(s + 1);
}
std::string LowerA(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
  return s;
}
// String.prototype.toLowerCase for whole names (non-ASCII letters too).
std::string LowerU(const std::string& s) {
  std::wstring w = Widen(s);
  if (!w.empty()) LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, w.data(), static_cast<int>(w.size()), w.data(), static_cast<int>(w.size()), nullptr, nullptr, 0);
  return Narrow(w);
}
bool EndsWithI(const std::string& s, const char* ext) {
  std::string l = LowerA(s);
  size_t n = strlen(ext);
  return l.size() >= n && l.compare(l.size() - n, n, ext) == 0;
}
bool HasExt(const std::string& rel, std::initializer_list<const char*> exts) {
  for (const char* e : exts)
    if (EndsWithI(rel, e)) return true;
  return false;
}
bool IsArchive(const std::string& r) { return HasExt(r, {".rpa", ".rpak", ".rpi"}); }
bool IsCompiled(const std::string& r) { return HasExt(r, {".rpyc", ".rpymc"}); }
bool IsImage(const std::string& r) { return HasExt(r, {".png", ".jpg", ".jpeg", ".webp", ".avif", ".gif", ".bmp", ".svg"}); }
bool IsAudio(const std::string& r) { return HasExt(r, {".ogg", ".opus", ".mp3", ".wav", ".flac", ".m4a", ".aac"}); }
bool IsVideo(const std::string& r) { return HasExt(r, {".webm", ".mp4", ".ogv", ".mkv", ".avi", ".mpg", ".mpeg"}); }
bool IsRpy(const std::string& r) { return EndsWithI(r, ".rpy"); }

// Line terminators and whitespace as JavaScript regular expressions see them (ASCII text here).
bool Ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
bool WordChar(char c) { return isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// Case-insensitive search for a word-ish needle (/\bword\b/i when `word` is true).
bool ContainsI(const std::string& hay, const std::string& needle, bool word) {
  std::string h = LowerA(hay), n = LowerA(needle);
  for (size_t i = h.find(n); i != std::string::npos; i = h.find(n, i + 1)) {
    if (!word) return true;
    bool left = i == 0 || !WordChar(h[i - 1]);
    bool right = i + n.size() >= h.size() || !WordChar(h[i + n.size()]);
    // \b is a boundary between \w and \W: "un.rpyc" starts and ends on word characters.
    if (left && right) return true;
  }
  return false;
}

// Decompiler banners are always written at the top: only the first 4096 characters are scanned.
std::string FindDecompilerSignature(const std::string& content) {
  std::wstring w = Widen(content);
  std::string head = Narrow(w.substr(0, 4096));
  // /decompiled\s+by/i
  std::string l = LowerA(head);
  for (size_t i = l.find("decompiled"); i != std::string::npos; i = l.find("decompiled", i + 1)) {
    size_t j = i + 10, k = j;
    while (k < l.size() && Ws(l[k])) ++k;
    if (k > j && l.compare(k, 2, "by") == 0) return Narrow(tx("\"Decompiled by\" 표기"));
  }
  const std::pair<const char*, const char*> words[] = {{"unrpyc", "unrpyc"}, {"un.rpyc", "un.rpyc"}, {"rpycdec", "rpycdec"}, {"unren", "UnRen"}, {"rpatool", "rpatool"}};
  for (const auto& w2 : words)
    if (ContainsI(head, w2.first, true)) return w2.second;
  return "";
}

std::string ReadText(const std::wstring& file) {
  std::string text;
  ReadFileUtf8(file, text);  // drops a UTF-8 byte-order mark
  return text;
}

// Files below a folder, skipping some folders entirely (forward-slash relative paths, NTFS order).
void ListFiles(const std::wstring& dir, const std::string& rel, const std::function<bool(const std::string&, bool)>& skip, std::vector<std::string>& out) {
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    std::wstring name = fd.cFileName;
    if (name == L"." || name == L"..") continue;
    std::string r = rel.empty() ? Narrow(name) : rel + "/" + Narrow(name);
    bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (skip && skip(r, isDir)) continue;
    if (isDir) ListFiles(dir + L"\\" + name, r, skip, out);
    else out.push_back(r);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
}

// (^|/)(a|b|c)$ on the last path segment, case-insensitive
bool LastSegmentIs(const std::string& rel, std::initializer_list<const char*> names) {
  std::string last = LowerA(BaseName(rel));
  for (const char* n : names)
    if (last == n) return true;
  return false;
}

bool SkipForImport(const std::string& rel, bool isDir) {
  if (isDir) return LastSegmentIs(rel, {"cache", "saves", ".git"});
  return IsCompiled(rel) || EndsWithI(rel, ".rpyb") || LastSegmentIs(rel, {"log.txt", "traceback.txt", "errors.txt"});
}

// /^label\s+[A-Za-z_]\w*\s*:/m
bool HasTopLevelLabel(const std::string& src) {
  size_t pos = 0;
  while (pos < src.size()) {
    if (src.compare(pos, 5, "label") == 0 && pos + 5 < src.size() && Ws(src[pos + 5])) {
      size_t i = pos + 5;
      while (i < src.size() && Ws(src[i])) ++i;
      if (i < src.size() && (isalpha(static_cast<unsigned char>(src[i])) || src[i] == '_')) {
        while (i < src.size() && WordChar(src[i])) ++i;
        while (i < src.size() && Ws(src[i])) ++i;
        if (i < src.size() && src[i] == ':') return true;
      }
    }
    size_t nl = src.find_first_of("\r\n", pos);
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
  return false;
}

// Ren'Py's automatic image name for a file in images/: lowercase basename, words split on spaces.
std::vector<std::string> ImageNameFromFile(const std::string& rel) {
  std::string base = BaseName(rel);
  size_t dot = base.find_last_of('.');
  if (dot != std::string::npos) base = base.substr(0, dot);
  base = Lower(base);
  std::vector<std::string> words;
  std::string cur;
  for (char c : base) {
    if (Ws(c)) {
      if (!cur.empty()) words.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) words.push_back(cur);
  return words;
}

std::string JoinWords(const std::vector<std::string>& w) {
  std::string s;
  for (size_t i = 0; i < w.size(); ++i) s += (i ? " " : "") + w[i];
  return s;
}
std::vector<std::string> SplitWords(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (Ws(c)) {
      if (!cur.empty()) out.push_back(cur);
      cur.clear();
    } else cur += c;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}
std::string FirstWord(const std::string& s) { return s.substr(0, s.find(' ')); }

struct CharacterDefine {
  std::string code, name, color, image;
  bool hasImage = false, nvl = false;
};

// First /PATTERN\s*=\s*["'](VALUE)["']/ match; `valueOk` checks the captured value.
bool FindKeyQuoted(const std::string& args, const std::string& key, std::string& value, const std::function<size_t(const std::string&, size_t)>& valueEnd) {
  for (size_t i = args.find(key); i != std::string::npos; i = args.find(key, i + 1)) {
    size_t j = i + key.size();
    while (j < args.size() && Ws(args[j])) ++j;
    if (j >= args.size() || args[j] != '=') continue;
    ++j;
    while (j < args.size() && Ws(args[j])) ++j;
    if (j >= args.size() || (args[j] != '"' && args[j] != '\'')) continue;
    size_t start = j + 1;
    size_t end = valueEnd(args, start);
    if (end == std::string::npos || end >= args.size() || (args[end] != '"' && args[end] != '\'')) continue;
    value = args.substr(start, end - start);
    return true;
  }
  return false;
}

std::vector<CharacterDefine> ParseCharacterDefines(const std::string& src) {
  std::vector<CharacterDefine> out;
  size_t pos = 0;
  while (pos < src.size()) {
    size_t lineEnd = src.find_first_of("\r\n", pos);
    size_t next = lineEnd == std::string::npos ? src.size() : lineEnd + 1;
    // ^define\s+([A-Za-z_]\w*)\s*=\s*(?:Character|DynamicCharacter)\(
    size_t i = pos;
    bool matched = false;
    if (src.compare(i, 6, "define") == 0 && i + 6 < src.size() && Ws(src[i + 6])) {
      i += 6;
      while (i < src.size() && Ws(src[i])) ++i;
      size_t cs = i;
      if (i < src.size() && (isalpha(static_cast<unsigned char>(src[i])) || src[i] == '_')) {
        while (i < src.size() && WordChar(src[i])) ++i;
        std::string code = src.substr(cs, i - cs);
        while (i < src.size() && Ws(src[i])) ++i;
        if (i < src.size() && src[i] == '=') {
          ++i;
          while (i < src.size() && Ws(src[i])) ++i;
          size_t open = std::string::npos;
          if (src.compare(i, 10, "Character(") == 0) open = i + 10;
          else if (src.compare(i, 17, "DynamicCharacter(") == 0) open = i + 17;
          if (open != std::string::npos) {
            // ([\s\S]*?)\)\s*$ — the first ")" followed by whitespace that reaches a line end
            for (size_t c = src.find(')', open); c != std::string::npos; c = src.find(')', c + 1)) {
              size_t k = c + 1;
              bool lineEndReached = k >= src.size();
              while (k < src.size() && Ws(src[k])) {
                if (src[k] == '\n' || src[k] == '\r') lineEndReached = true;
                ++k;
              }
              if (k >= src.size()) lineEndReached = true;
              if (!lineEndReached) continue;
              std::string args = src.substr(open, c - open);
              CharacterDefine d;
              d.code = code;
              d.name = code;
              // /^\s*(?:_\(\s*)?(["'])((?:\\.|(?!\1).)*)\1/
              size_t a = 0;
              while (a < args.size() && Ws(args[a])) ++a;
              if (args.compare(a, 2, "_(") == 0) {
                size_t b = a + 2;
                while (b < args.size() && Ws(args[b])) ++b;
                if (b < args.size() && (args[b] == '"' || args[b] == '\'')) a = b;
              }
              if (a < args.size() && (args[a] == '"' || args[a] == '\'')) {
                char q = args[a];
                size_t b = a + 1;
                bool ok = false;
                while (b < args.size()) {
                  if (args[b] == '\n' || args[b] == '\r') break;
                  if (args[b] == '\\' && b + 1 < args.size() && args[b + 1] != '\n' && args[b + 1] != '\r') {
                    b += 2;
                    continue;
                  }
                  if (args[b] == q) {
                    ok = true;
                    break;
                  }
                  ++b;
                }
                if (ok) d.name = args.substr(a + 1, b - a - 1);
              }
              std::string color;
              d.color = FindKeyQuoted(args, "color", color,
                                      [](const std::string& s, size_t st) -> size_t {
                                        if (st >= s.size() || s[st] != '#') return std::string::npos;
                                        size_t e = st + 1;
                                        while (e < s.size() && isxdigit(static_cast<unsigned char>(s[e])) && e - st - 1 < 8) ++e;
                                        size_t n = e - st - 1;
                                        return n >= 3 && n <= 8 ? e : std::string::npos;
                                      })
                            ? color
                            : "#ffffff";
              std::string image;
              d.hasImage = FindKeyQuoted(args, "image", image, [](const std::string& s, size_t st) -> size_t {
                size_t e = s.find_first_of("\"'", st);
                return e == std::string::npos || e == st ? std::string::npos : e;
              });
              d.image = image;
              // /kind\s*=\s*nvl/
              for (size_t k2 = args.find("kind"); k2 != std::string::npos; k2 = args.find("kind", k2 + 1)) {
                size_t m = k2 + 4;
                while (m < args.size() && Ws(args[m])) ++m;
                if (m < args.size() && args[m] == '=') {
                  ++m;
                  while (m < args.size() && Ws(args[m])) ++m;
                  if (args.compare(m, 3, "nvl") == 0) d.nvl = true;
                }
              }
              out.push_back(d);
              // continue scanning from the line after the closing parenthesis
              size_t after = src.find_first_of("\r\n", c);
              next = after == std::string::npos ? src.size() : after + 1;
              matched = true;
              break;
            }
          }
        }
      }
    }
    (void)matched;
    pos = next;
  }
  return out;
}

struct Options {
  std::string title, version, buildName;
  bool hasTitle = false, hasVersion = false, hasBuildName = false;
  int width = 0, height = 0;
};

// ^define\s+KEY\s*=\s*(?:_\()?\s*("(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')  (multiline)
bool QuotedDefine(const std::string& opt, const std::string& key, std::string& value) {
  size_t pos = 0;
  while (pos <= opt.size()) {
    size_t i = pos;
    if (opt.compare(i, 6, "define") == 0 && i + 6 < opt.size() && Ws(opt[i + 6])) {
      i += 6;
      while (i < opt.size() && Ws(opt[i])) ++i;
      if (opt.compare(i, key.size(), key) == 0) {
        i += key.size();
        while (i < opt.size() && Ws(opt[i])) ++i;
        if (i < opt.size() && opt[i] == '=') {
          ++i;
          while (i < opt.size() && Ws(opt[i])) ++i;
          if (opt.compare(i, 2, "_(") == 0) i += 2;
          while (i < opt.size() && Ws(opt[i])) ++i;
          if (i < opt.size() && (opt[i] == '"' || opt[i] == '\'')) {
            char q = opt[i];
            size_t j = i + 1;
            bool ok = false;
            while (j < opt.size()) {
              if (opt[j] == '\\' && j + 1 < opt.size()) {
                j += 2;
                continue;
              }
              if (opt[j] == q) {
                ok = true;
                break;
              }
              ++j;
            }
            if (ok) {
              std::string raw = opt.substr(i + 1, j - i - 1), out;
              // .replace(/\\(.)/g, '$1') — "." does not match line breaks
              for (size_t k = 0; k < raw.size(); ++k) {
                if (raw[k] == '\\' && k + 1 < raw.size() && raw[k + 1] != '\n' && raw[k + 1] != '\r') {
                  out += raw[++k];
                  continue;
                }
                out += raw[k];
              }
              value = out;
              return true;
            }
          }
        }
      }
    }
    size_t nl = opt.find_first_of("\r\n", pos);
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
  return false;
}

Options ReadGameOptions(const std::wstring& gameDir) {
  Options o;
  if (FileExists(gameDir + L"\\options.rpy")) {
    std::string opt = ReadText(gameDir + L"\\options.rpy");
    o.hasTitle = QuotedDefine(opt, "config.name", o.title);
    o.hasVersion = QuotedDefine(opt, "config.version", o.version);
    o.hasBuildName = QuotedDefine(opt, "build.name", o.buildName);
  }
  if (FileExists(gameDir + L"\\gui.rpy")) {
    std::string gui = ReadText(gameDir + L"\\gui.rpy");
    for (size_t i = gui.find("gui.init("); i != std::string::npos; i = gui.find("gui.init(", i + 1)) {
      size_t j = i + 9;
      auto sp = [&] {
        while (j < gui.size() && Ws(gui[j])) ++j;
      };
      auto num = [&](int& v) {
        size_t s = j;
        while (j < gui.size() && isdigit(static_cast<unsigned char>(gui[j]))) ++j;
        if (j == s) return false;
        v = std::stoi(gui.substr(s, j - s));
        return true;
      };
      int w = 0, h = 0;
      sp();
      if (!num(w)) continue;
      sp();
      if (j >= gui.size() || gui[j] != ',') continue;
      ++j;
      sp();
      if (!num(h)) continue;
      sp();
      if (j >= gui.size() || gui[j] != ')') continue;
      o.width = w;
      o.height = h;
      break;
    }
  }
  return o;
}

// script.rpy first, then String.localeCompare order.
bool ChapterLess(const std::string& a, const std::string& b) {
  if (a == b) return false;
  if (a == "script.rpy") return true;
  if (b == "script.rpy") return false;
  std::wstring wa = W(a), wb = W(b);
  int r = CompareStringEx(LOCALE_NAME_INVARIANT, SORT_STRINGSORT, wa.c_str(), static_cast<int>(wa.size()), wb.c_str(), static_cast<int>(wb.size()), nullptr,
                          nullptr, 0);
  return r == CSTR_LESS_THAN;
}

const char* kReserved[] = {"rennode_characters.rpy", "rennode_transforms.rpy", "rennode_ui.rpy", "rennode_title.rpy", "rennode_plugins.rpy",
                           "gui.rpy",                "options.rpy",            "screens.rpy",    "guisupport.rpy",    "rennode_guisupport.rpy"};
}  // namespace

// ---------------------------------------------------------------------------------------------------
// Copyright protection

bool AssertImportableScript(const std::wstring& fileLabel, const std::string& content, std::wstring& error) {
  std::wstring base = fileLabel.substr(fileLabel.find_last_of(L"\\/") + 1);
  if (!IsRpy(Narrow(fileLabel))) {
    error = tx("{0}: 빌드 전 평문 .rpy 소스만 불러올 수 있습니다.", {base});
    return false;
  }
  std::string sig = FindDecompilerSignature(content);
  if (!sig.empty()) {
    error = tx("{0}: 외부 디컴파일 도구({1})로 복원된 소스로 판단되어 불러오기를 차단했습니다.", {base, W(sig)});
    return false;
  }
  return true;
}

bool AssertImportableFolder(const std::wstring& root, std::wstring& error) {
  if (!DirExists(root)) {
    error = tx("선택한 폴더를 찾을 수 없습니다.");
    return false;
  }
  std::vector<std::string> files;
  ListFiles(root, "", [](const std::string& rel, bool isDir) { return isDir && LastSegmentIs(rel, {"cache", "saves", ".git", "node_modules"}); }, files);
  if (files.size() > 50000) {
    error = tx("파일이 너무 많습니다 ({0}개). Ren'Py 프로젝트 폴더나 game 폴더를 선택해주세요.", {std::to_wstring(files.size())});
    return false;
  }
  std::vector<std::wstring> reasons;
  std::unordered_set<std::string> lowerSet;
  for (const auto& f : files) lowerSet.insert(LowerA(f));
  auto first3 = [](const std::vector<std::string>& v) {
    std::wstring s;
    for (size_t i = 0; i < v.size() && i < 3; ++i) s += (i ? L", " : L"") + W(v[i]);
    return s;
  };
  std::vector<std::string> archives, exes, orphans, rpys;
  for (const auto& f : files) {
    if (IsArchive(f)) archives.push_back(f);
    if (EndsWithI(f, ".exe")) exes.push_back(f);
    if (IsCompiled(f)) {
      std::string src = LowerA(f);
      src.pop_back();  // .rpyc → .rpy, .rpymc → .rpym
      if (!lowerSet.count(src)) orphans.push_back(f);
    }
    if (IsRpy(f)) rpys.push_back(f);
  }
  if (!archives.empty()) reasons.push_back(tx("빌드된 게임 아카이브 발견: {0}{1}", {first3(archives), archives.size() > 3 ? tx(" 외") : L""}));
  if (!exes.empty()) reasons.push_back(tx("실행 파일(.exe) 발견: {0} — 배포용 빌드 결과물은 불러올 수 없습니다.", {first3(exes)}));
  bool engine = lowerSet.count("renpy/__init__.py") > 0;
  for (const auto& f : files) {
    std::string l = LowerA(f);
    if (l.rfind("lib/py", 0) == 0 && l.size() > 6 && isdigit(static_cast<unsigned char>(l[6]))) engine = true;
  }
  if (engine) reasons.push_back(tx("Ren'Py 실행 엔진 폴더(renpy/, lib/)가 포함된 배포본입니다."));
  if (!orphans.empty()) reasons.push_back(tx("원본 .rpy 없이 컴파일된 스크립트만 있습니다: {0}{1}", {first3(orphans), orphans.size() > 3 ? tx(" 외") : L""}));
  for (const auto& f : rpys) {
    std::string sig = FindDecompilerSignature(ReadText(root + L"\\" + ToBack(W(f))));
    if (!sig.empty()) {
      reasons.push_back(tx("{0}: 외부 디컴파일 도구({1})의 흔적이 있습니다.", {W(f), W(sig)}));
      break;
    }
  }
  if (!reasons.empty()) {
    std::wstring joined;
    for (size_t i = 0; i < reasons.size(); ++i) joined += (i ? L"\n- " : L"") + reasons[i];
    error = tx("저작권 보호를 위해 불러오기를 차단했습니다.\n- {0}", {joined});
    return false;
  }
  if (rpys.empty()) {
    error = tx("불러올 .rpy 소스 파일이 없습니다.");
    return false;
  }
  return true;
}

std::string ValidateScriptFileName(const std::string& fileName, const Json& otherScripts, const Json& rawFiles, bool* nameTaken) {
  if (nameTaken) *nameTaken = false;
  std::string name = Narrow(Widen(Trim(fileName)));
  std::string lower = LowerU(name);
  if (!EndsWithI(name, ".rpy")) return Narrow(tx("파일 이름은 .rpy로 끝나야 합니다."));
  size_t start = 0;
  while (start <= name.size()) {
    size_t slash = name.find('/', start);
    std::string seg = name.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
    if (seg.empty() || seg == "." || seg == "..") return Narrow(tx("잘못된 폴더 경로입니다."));
    // /^[\p{L}\p{N}_\-.]+$/u
    for (wchar_t c : Widen(seg)) {
      WORD t = 0;
      GetStringTypeW(CT_CTYPE1, &c, 1, &t);
      if (!(c == L'_' || c == L'-' || c == L'.' || (t & (C1_ALPHA | C1_DIGIT)))) return Narrow(tx("파일 이름에는 문자, 숫자, _, -, . 만 사용할 수 있습니다."));
    }
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  for (const char* r : kReserved)
    if (lower == r) {
      if (nameTaken) *nameTaken = true;
      return Narrow(tx("{0}은(는) 스튜디오가 사용하는 파일 이름입니다.", {W(name)}));
    }
  for (const Json& s : otherScripts.items())
    if (LowerU(s["fileName"].str()) == lower) {
      if (nameTaken) *nameTaken = true;
      return Narrow(tx("같은 이름의 스크립트 파일이 이미 있습니다."));
    }
  for (const Json& f : rawFiles.items())
    if (LowerU(f.str()) == lower) {
      if (nameTaken) *nameTaken = true;
      return Narrow(tx("가져온 원본 스크립트와 이름이 겹칩니다."));
    }
  return "";
}

// ---------------------------------------------------------------------------------------------------
// Whole project import

bool ImportRenpyProjectFolder(const std::wstring& sourceDir, const std::string& projectId, const std::wstring& projectDir, const std::string& name,
                              const std::string& sdkPath, const std::string& now, ImportReport& out, std::wstring& error) {
  if (!AssertImportableFolder(sourceDir, error)) return false;
  std::wstring gameDir = DirExists(sourceDir + L"\\game") ? sourceDir + L"\\game" : sourceDir;

  std::vector<std::string> files;
  ListFiles(gameDir, "", SkipForImport, files);
  std::vector<std::pair<std::string, std::string>> sources;  // insertion order, like the Map
  for (const auto& f : files)
    if (IsRpy(f)) sources.push_back({f, ReadText(gameDir + L"\\" + ToBack(W(f)))});
  auto sourceOf = [&](const std::string& f) -> const std::string& {
    for (const auto& s : sources)
      if (s.first == f) return s.second;
    static const std::string empty;
    return empty;
  };

  std::vector<std::string> chapterFiles;
  for (const auto& s : sources)
    if (LowerA(s.first).rfind("tl/", 0) != 0 && HasTopLevelLabel(s.second)) chapterFiles.push_back(s.first);
  std::stable_sort(chapterFiles.begin(), chapterFiles.end(), ChapterLess);
  std::unordered_set<std::string> chapterSet(chapterFiles.begin(), chapterFiles.end());
  Json rawFiles = Json::Array();
  for (const auto& s : sources)
    if (!chapterSet.count(s.first)) rawFiles.push(S(s.first));

  // Copy everything except the chapter scripts (those are regenerated from nodes).
  {
    std::vector<std::string> all;
    ListFiles(gameDir, "", SkipForImport, all);
    for (const auto& f : all) {
      if (chapterSet.count(f)) continue;
      std::wstring target = projectDir + L"\\game\\" + ToBack(W(f));
      SHCreateDirectoryExW(nullptr, target.substr(0, target.find_last_of(L'\\')).c_str(), nullptr);
      CopyFileW((gameDir + L"\\" + ToBack(W(f))).c_str(), target.c_str(), FALSE);
    }
  }

  Json project = CreateBlankProject(projectId, name, now, sdkPath);
  Options opts = ReadGameOptions(gameDir);
  Json& st = *project.find("settings");
  st.set("gameTitle", S(opts.hasTitle && !opts.title.empty() ? opts.title : name));
  if (opts.hasVersion && !opts.version.empty()) st.set("version", S(opts.version));
  if (opts.hasBuildName && !opts.buildName.empty()) st.set("buildName", S(opts.buildName));
  if (opts.width && opts.height) {
    st.set("resolutionWidth", N(opts.width));
    st.set("resolutionHeight", N(opts.height));
  }
  st.set("studioUi", B(false));
  std::string title = st["gameTitle"].str();
  project.find("titleScreen")->set("titleText", S(title));
  for (Json& preset : project.find("uiPresets")->items()) preset.find("title")->set("titleText", S(title));
  project.set("rawFiles", rawFiles);
  project.set("nodes", Json::Array());
  project.set("edges", Json::Array());
  project.set("scripts", Json::Array());

  // ---- assets
  int seq = 0;
  auto nextId = [&](const char* p) {
    ++seq;
    std::string b36;
    for (int v = seq; v; v /= 36) b36.insert(b36.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36]);
    return std::string(p) + "_" + b36;
  };
  std::vector<std::pair<std::string, std::string>> imagesByName;  // ordered map: name → rel
  auto setImage = [&](const std::string& k, const std::string& v) {
    for (auto& e : imagesByName)
      if (e.first == k) {
        e.second = v;
        return;
      }
    imagesByName.push_back({k, v});
  };
  auto hasImage = [&](const std::string& k) {
    for (auto& e : imagesByName)
      if (e.first == k) return true;
    return false;
  };
  for (const auto& f : files) {
    std::string l = LowerA(f);
    if (IsImage(f) && (l.rfind("images/", 0) == 0 || l.find("/images/") != std::string::npos)) setImage(JoinWords(ImageNameFromFile(f)), f);
  }
  // Simple `image name = "file"` statements add to the automatic names.
  // /^image\s+([A-Za-z0-9_ ]+?)\s*=\s*["']([^"']+\.(?:png|jpe?g|webp|avif|gif))["']\s*$/gim
  for (const auto& src : sources) {
    const std::string& s = src.second;
    size_t pos = 0;
    while (pos < s.size()) {
      size_t e = s.find_first_of("\r\n", pos);
      std::string line = s.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
      std::string ll = LowerA(line);
      if (ll.rfind("image", 0) == 0 && line.size() > 5 && Ws(line[5])) {
        size_t i = 5;
        while (i < line.size() && Ws(line[i])) ++i;
        size_t ns = i;
        while (i < line.size() && (isalnum(static_cast<unsigned char>(line[i])) || line[i] == '_' || line[i] == ' ')) ++i;
        size_t ne = i;
        while (i < line.size() && Ws(line[i])) ++i;
        if (ne > ns && i < line.size() && line[i] == '=') {
          ++i;
          while (i < line.size() && Ws(line[i])) ++i;
          if (i < line.size() && (line[i] == '"' || line[i] == '\'')) {
            size_t q = line.find_first_of("\"'", i + 1);
            if (q != std::string::npos) {
              std::string file = line.substr(i + 1, q - i - 1);
              size_t rest = q + 1;
              while (rest < line.size() && Ws(line[rest])) ++rest;
              if (rest == line.size() && !file.empty() && HasExt(file, {".png", ".jpg", ".jpeg", ".webp", ".avif", ".gif"})) {
                std::string imgName = JoinWords(SplitWords(Lower(Trim(line.substr(ns, ne - ns)))));
                std::string target;
                for (const std::string& c : {file, "images/" + file})
                  if (FileExists(gameDir + L"\\" + ToBack(W(c)))) {
                    target = c;
                    break;
                  }
                if (!target.empty() && !hasImage(imgName)) {
                  std::replace(target.begin(), target.end(), '\\', '/');
                  setImage(imgName, target);
                }
              }
            }
          }
        }
      }
      if (e == std::string::npos) break;
      pos = e + 1;
    }
  }

  Json backgrounds = Json::Array();
  for (const auto& [imgName, rel] : imagesByName) {
    if (FirstWord(imgName) != "bg") continue;
    backgrounds.push(Obj({{"id", S(nextId("bg"))}, {"name", S(imgName)}, {"folder", S("imported")}, {"tags", Json::Array()}, {"filePath", S("game/" + rel)},
                          {"imageTag", S(imgName)}}));
  }

  Json characters = Json::Array();
  std::vector<CharacterDefine> defines;
  for (const auto& s : sources) {
    auto d = ParseCharacterDefines(s.second);
    defines.insert(defines.end(), d.begin(), d.end());
  }
  std::unordered_set<std::string> seenCodes, groups;
  for (const auto& e : imagesByName) groups.insert(FirstWord(e.first));
  for (const auto& d : defines) {
    if (!seenCodes.insert(d.code).second) continue;
    std::string tag;
    bool hasTag = false;
    if (d.hasImage && !d.image.empty()) {
      tag = d.image;
      hasTag = true;
    } else {
      for (const std::string& t : {Lower(d.name), Lower(d.code)})
        if (groups.count(t)) {
          tag = t;
          hasTag = true;
          break;
        }
    }
    Json sprites = Json::Array();
    if (hasTag) {
      for (const auto& [imgName, rel] : imagesByName) {
        auto words = SplitWords(imgName);
        if (words.empty() || words[0] != tag || words.size() < 2) continue;
        std::string expr;
        for (size_t i = 1; i < words.size(); ++i) expr += (i > 1 ? " " : "") + words[i];
        sprites.push(Obj({{"id", S(nextId("sp"))}, {"outfit", S("default")}, {"pose", S("default")}, {"expression", S(expr)}, {"filePath", S("game/" + rel)},
                          {"tags", Json::Array()}, {"imageTag", S(imgName)}}));
      }
    }
    Json c = Obj({{"id", S(nextId("char"))}, {"displayName", S(d.name)}, {"codeId", S(d.code)}, {"nameColor", S(d.color)}, {"sprites", sprites}, {"external", B(true)}});
    if (hasTag) c.set("imageTag", S(tag));
    characters.push(c);
  }
  Json audio = Json::Array(), videos = Json::Array();
  for (const auto& f : files)
    if (IsAudio(f))
      audio.push(Obj({{"id", S(nextId("aud"))}, {"name", S(BaseName(f))}, {"category", S("sfx")}, {"folder", S("imported")}, {"tags", Json::Array()},
                      {"filePath", S("game/" + f)}}));
  for (const auto& f : files)
    if (IsVideo(f)) videos.push(Obj({{"id", S(nextId("vid"))}, {"name", S(BaseName(f))}, {"folder", S("imported")}, {"filePath", S("game/" + f)}}));
  project.set("backgrounds", backgrounds);
  project.set("characters", characters);
  project.set("audio", audio);
  project.set("videos", videos);

  // ---- chapters
  auto pr = CreateProjectResolvers(project, "imp_");
  std::vector<std::pair<std::string, std::string>> usage;  // audio id → bgm/sfx/voice (first use wins)
  auto baseAudio = pr->resolvers.audio;
  pr->resolvers.audio = [baseAudio, &usage](const std::string& p, const std::string& channel) -> std::optional<std::string> {
    auto id = baseAudio(p, channel);
    if (!id) id = baseAudio("audio/" + p, channel);
    if (id && std::none_of(usage.begin(), usage.end(), [&](const auto& u) { return u.first == *id; }))
      usage.push_back({*id, channel == "music" ? "bgm" : channel == "voice" ? "voice" : "sfx"});
    return id;
  };
  out = {};
  for (size_t idx = 0; idx < chapterFiles.size(); ++idx) {
    const std::string& rel = chapterFiles[idx];
    std::string scriptId = "script_" + std::to_string(idx + 1);
    std::string t = rel;
    if (EndsWithI(t, ".rpy")) t = t.substr(0, t.size() - 4);
    ParseOptions po;
    po.scriptId = scriptId;
    po.idPrefix = "c" + std::to_string(idx + 1) + "_";
    po.resolvers = &pr->resolvers;
    po.originY = 80;
    ParsedScript parsed = ParseRenpyScript(sourceOf(rel), po);
    Json script = Obj({{"id", S(scriptId)}, {"fileName", S(rel)}, {"title", S(t)}, {"preamble", S(parsed.preamble)}, {"epilogue", S(parsed.epilogue)}});
    project.find("scripts")->push(script);
    for (const Json& n : parsed.nodes.items()) project.find("nodes")->push(n);
    for (const Json& e : parsed.edges.items()) project.find("edges")->push(e);
    out.codeNodeCount += parsed.codeNodeCount;
    for (const auto& w : parsed.warnings) out.warnings.push_back(rel + ": " + w);
  }
  for (Json& a : project.find("audio")->items())
    for (const auto& u : usage)
      if (u.first == a["id"].str()) a.set("category", S(u.second));
  for (const Json& c : pr->newCharacters.items()) project.find("characters")->push(c);

  if (!project["scripts"].size()) {
    error = tx("라벨(label)이 있는 .rpy 스크립트를 찾지 못했습니다.");
    return false;
  }
  bool entry = false;
  for (Json& n : project.find("nodes")->items())
    if (n["type"].str() == "start" && n["data"]["labelName"].str() == "start") {
      n.find("data")->set("isEntry", B(true));
      entry = true;
      break;
    }
  if (!entry) out.warnings.push_back(Narrow(tx("label start 를 찾지 못했습니다. 게임 시작 라벨을 지정해주세요.")));
  out.chapterCount = project["scripts"].size();
  out.project = std::move(project);
  return true;
}

// ---------------------------------------------------------------------------------------------------
// Adding chapter files

bool ImportScriptFilesIntoProject(const Json& projectIn, const std::vector<std::wstring>& sourcePaths, const std::string& stamp, ImportReport& out,
                                  std::wstring& error) {
  Json next = projectIn;
  auto pr = CreateProjectResolvers(next, "imp" + stamp + "_");
  out = {};
  size_t added = 0;
  for (size_t idx = 0; idx < sourcePaths.size(); ++idx) {
    const std::wstring& src = sourcePaths[idx];
    std::string content = ReadText(src);
    if (!AssertImportableScript(src, content, error)) return false;
    std::string base = Narrow(src.substr(src.find_last_of(L"\\/") + 1));
    std::string fileName = base;
    int k = 2;
    for (;;) {
      bool taken = false;
      std::string err = ValidateScriptFileName(fileName, next["scripts"], next["rawFiles"], &taken);
      if (err.empty()) break;
      if (!taken) {
        error = W(base) + L": " + W(err);
        return false;
      }
      // a name already in use gets _2, _3, … before .rpy
      std::string stem = EndsWithI(base, ".rpy") ? base.substr(0, base.size() - 4) : base;
      fileName = stem + "_" + std::to_string(k++) + ".rpy";
    }
    std::string scriptId = "script_" + stamp + "_" + std::to_string(idx + 1);
    std::string t = fileName.substr(0, fileName.size() - 4);
    ParseOptions po;
    po.scriptId = scriptId;
    po.idPrefix = "f" + stamp + std::to_string(idx + 1) + "_";
    po.resolvers = &pr->resolvers;
    po.originY = 80;
    ParsedScript parsed = ParseRenpyScript(content, po);
    if (!next.find("scripts")) next.set("scripts", Json::Array());
    next.find("scripts")->push(Obj({{"id", S(scriptId)}, {"fileName", S(fileName)}, {"title", S(t)}, {"preamble", S(parsed.preamble)}, {"epilogue", S(parsed.epilogue)}}));
    for (const Json& n : parsed.nodes.items()) next.find("nodes")->push(n);
    for (const Json& e : parsed.edges.items()) next.find("edges")->push(e);
    out.codeNodeCount += parsed.codeNodeCount;
    for (const auto& w : parsed.warnings) out.warnings.push_back(fileName + ": " + w);
    ++added;
  }
  for (const Json& c : pr->newCharacters.items()) next.find("characters")->push(c);
  out.chapterCount = added;
  out.project = std::move(next);
  return true;
}

// ---------------------------------------------------------------------------------------------------
// Ren'Py's tutorial: lessons chained in the order of the official lesson list

bool IsRenpyTutorialFolder(const std::wstring& sourceDir, std::wstring& gameDir) {
  gameDir = FileExists(sourceDir + L"\\game\\script.rpy") ? sourceDir + L"\\game" : sourceDir;
  std::wstring script = gameDir + L"\\script.rpy";
  return FileExists(script) && ReadText(script).find("Tutorial(\"tutorial_playing\"") != std::string::npos;
}

namespace {
struct Lesson {
  std::string label, title, section;
  bool moves = true;
};

// Section(_("…")) / Tutorial("label", _("Title"), move=…) in script order
std::vector<Lesson> ReadLessonList(const std::string& s) {
  std::vector<Lesson> lessons;
  std::string section;
  size_t i = 0;
  while (i < s.size()) {
    size_t sec = s.find("Section(_(\"", i), tut = s.find("Tutorial(\"", i);
    if (sec == std::string::npos && tut == std::string::npos) break;
    if (sec != std::string::npos && (tut == std::string::npos || sec < tut)) {
      size_t a = sec + 11, b = s.find('"', a);
      // ([^"]+)"\)\)
      if (b != std::string::npos && b > a && s.compare(b, 3, "\"))") == 0) section = s.substr(a, b - a);
      i = sec + 1;
      continue;
    }
    // Tutorial\("(\w+)",\s*_\("([^"]+)"\)(?:,\s*move=([\w"]+))?\)
    size_t a = tut + 10, b = a;
    while (b < s.size() && WordChar(s[b])) ++b;
    bool ok = b > a && s.compare(b, 2, "\",") == 0;
    Lesson l;
    if (ok) {
      l.label = s.substr(a, b - a);
      size_t c = b + 2;
      while (c < s.size() && Ws(s[c])) ++c;
      ok = s.compare(c, 3, "_(\"") == 0;
      if (ok) {
        size_t d = c + 3, e = s.find('"', d);
        ok = e != std::string::npos && e > d && s.compare(e, 2, "\")") == 0;
        if (ok) {
          l.title = s.substr(d, e - d);
          size_t f = e + 2;
          std::string move;
          if (s.compare(f, 1, ",") == 0) {
            size_t g = f + 1;
            while (g < s.size() && Ws(s[g])) ++g;
            if (s.compare(g, 5, "move=") == 0) {
              size_t h = g + 5, m = h;
              while (m < s.size() && (WordChar(s[m]) || s[m] == '"')) ++m;
              if (m > h && m < s.size() && s[m] == ')') {
                move = s.substr(h, m - h);
                f = m;
              }
            }
          }
          ok = f < s.size() && s[f] == ')';
          l.moves = move != "None";
        }
      }
    }
    if (ok) {
      l.section = section;
      lessons.push_back(l);
    }
    i = tut + 1;
  }
  return lessons;
}
}  // namespace

Json ArrangeTutorialProject(const Json& project, const std::wstring& tutorialGameDir, int* linkedOut) {
  if (linkedOut) *linkedOut = 0;
  std::wstring scriptFile = tutorialGameDir + L"\\script.rpy";
  if (!FileExists(scriptFile)) return project;
  std::vector<Lesson> all = ReadLessonList(ReadText(scriptFile));

  Json nodes = project["nodes"];
  Json edges = project["edges"];
  auto findNode = [&](const std::string& id) -> Json* {
    for (Json& n : nodes.items())
      if (n["id"].str() == id) return &n;
    return nullptr;
  };
  std::map<std::string, std::string> labelNode;  // label → node id
  for (const Json& n : nodes.items())
    if (n["type"].str() == "start") labelNode[n["data"]["labelName"].str()] = n["id"].str();
  std::vector<Lesson> lessons;
  for (const auto& l : all)
    if (labelNode.count(l.label)) lessons.push_back(l);
  if (lessons.empty()) return project;
  std::unordered_set<std::string> lessonLabels;
  for (const auto& l : lessons) lessonLabels.insert(l.label);
  std::string mainId = project["scripts"][size_t(0)]["id"].str();
  auto scriptOfNode = [&](const std::string& id) { return (*findNode(id))["scriptId"].str(); };

  int seq = 0;
  auto newId = [&](const std::string& kind) {
    std::string b36;
    int v = seq++;
    if (!v) b36 = "0";
    for (; v; v /= 36) b36.insert(b36.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36]);
    return "tut_" + kind + "_" + b36;
  };
  auto link = [&](const std::string& s, const std::string& t) {
    edges.push(Obj({{"id", S(newId("e"))}, {"source", S(s)}, {"target", S(t)}, {"sourceHandle", Json()}}));
  };
  auto outgoing = [&](const std::string& id) {
    std::vector<std::string> v;
    for (const Json& e : edges.items())
      if (e["source"].str() == id) v.push_back(e["target"].str());
    return v;
  };

  // `return` nodes finishing a lesson plus verbatim code nodes on the way; follows edges and jumps.
  auto lessonEnds = [&](const std::string& startId, std::vector<std::string>& ends, std::vector<std::string>& code) {
    std::unordered_set<std::string> seen;
    std::vector<std::string> stack{startId};
    while (!stack.empty()) {
      std::string id = stack.back();
      stack.pop_back();
      if (!seen.insert(id).second) continue;
      Json* n = findNode(id);
      if (!n) continue;
      std::string type = (*n)["type"].str();
      if (type == "start" && id != startId && lessonLabels.count((*n)["data"]["labelName"].str())) continue;
      if (type == "end") {
        ends.push_back(id);
        continue;
      }
      if (type == "code") code.push_back(id);
      if (type == "jump") {
        auto it = labelNode.find((*n)["data"]["targetLabel"].str());
        if (it != labelNode.end()) stack.push_back(it->second);
        continue;
      }
      for (const auto& t : outgoing(id)) stack.push_back(t);
    }
  };

  std::map<std::string, std::string> chapterLabels;
  for (const auto& p : ScriptEntryLabels(project["scripts"])) chapterLabels[p.first] = p.second;
  auto jumpTargetFor = [&](const Lesson* next, const std::string& fromScript) -> std::string {
    if (!next) return "end";
    std::string sid = scriptOfNode(labelNode[next->label]);
    if (sid == fromScript) return next->label;
    auto it = chapterLabels.find(sid);
    return it != chapterLabels.end() && !it->second.empty() ? it->second : next->label;
  };

  std::vector<std::string> scriptOrder;
  for (const auto& l : lessons) {
    std::string sid = scriptOfNode(labelNode[l.label]);
    if (!sid.empty() && sid != mainId && std::find(scriptOrder.begin(), scriptOrder.end(), sid) == scriptOrder.end()) scriptOrder.push_back(sid);
  }

  auto transitionCode = [](const Lesson& from, const Lesson* to) {
    std::vector<std::string> lines{"hide example"};
    if (to && !from.moves && to->moves) lines.insert(lines.end(), {"show eileen happy at center", "with move"});
    if (to && from.moves && !to->moves) lines.insert(lines.end(), {"show eileen happy at left", "with move"});
    if (!to && !from.moves) lines.insert(lines.end(), {"show eileen happy at center", "with move"});
    if (to) lines.push_back("$ reset_example()");
    std::string s;
    for (size_t i = 0; i < lines.size(); ++i) s += (i ? "\n" : "") + lines[i];
    return s;
  };

  int linked = 0;
  for (size_t i = 0; i < lessons.size(); ++i) {
    const Lesson& lesson = lessons[i];
    const Lesson* next = i + 1 < lessons.size() ? &lessons[i + 1] : nullptr;
    std::vector<std::string> ends, code;
    lessonEnds(labelNode[lesson.label], ends, code);
    for (const auto& id : code) {
      Json* node = findNode(id);
      Json& d = *node->find("data");
      std::string src = d["code"].str();
      std::vector<std::string> lines;
      size_t p = 0;
      while (true) {
        size_t e = src.find('\n', p);
        lines.push_back(src.substr(p, e == std::string::npos ? std::string::npos : e - p));
        if (e == std::string::npos) break;
        p = e + 1;
      }
      // /^\s+return\s*$/
      auto isReturn = [](const std::string& l, std::string& indent) {
        size_t a = 0;
        while (a < l.size() && Ws(l[a])) ++a;
        if (a == 0 || l.compare(a, 6, "return") != 0) return false;
        size_t b = a + 6;
        while (b < l.size() && Ws(l[b])) ++b;
        if (b != l.size()) return false;
        indent = l.substr(0, a);
        return true;
      };
      std::string indent;
      if (std::none_of(lines.begin(), lines.end(), [&](const std::string& l) { return isReturn(l, indent); })) continue;
      std::string target = jumpTargetFor(next, (*node)["scriptId"].str());
      std::string outCode;
      bool firstLine = true;
      for (const auto& l : lines) {
        std::string ind;
        std::vector<std::string> repl;
        if (isReturn(l, ind)) {
          std::string tc = transitionCode(lesson, next) + "\njump " + target;
          size_t q = 0;
          while (true) {
            size_t e = tc.find('\n', q);
            repl.push_back(ind + tc.substr(q, e == std::string::npos ? std::string::npos : e - q));
            if (e == std::string::npos) break;
            q = e + 1;
          }
        } else {
          repl.push_back(l);
        }
        for (const auto& r : repl) {
          outCode += (firstLine ? "" : "\n") + r;
          firstLine = false;
        }
      }
      d.set("code", S(outCode));
      ++linked;
    }
    for (const auto& id : ends) {
      Json* end = findNode(id);
      std::string endScript = (*end)["scriptId"].str();
      double ex = (*end)["position"]["x"].asNumber(), ey = (*end)["position"]["y"].asNumber();
      end->set("type", S("code"));
      end->set("data", Obj({{"title", S(next ? Narrow(tx("다음: {0}", {W(next->title)})) : Narrow(tx("튜토리얼 마무리")))}, {"code", S(transitionCode(lesson, next))}}));
      std::string nextStart = next ? labelNode[next->label] : "";
      if (next && scriptOfNode(nextStart) == endScript) {
        link(id, nextStart);
      } else if (next) {
        std::string sw = newId("sw");
        nodes.push(Obj({{"id", S(sw)}, {"type", S("scriptSwitch")}, {"position", Obj({{"x", N(ex + 300)}, {"y", N(ey)}})}, {"data", Obj({{"targetScriptId", S(scriptOfNode(nextStart))}})},
                        {"scriptId", S(endScript)}}));
        link(id, sw);
      } else {
        std::string jp = newId("jump");
        nodes.push(Obj({{"id", S(jp)}, {"type", S("jump")}, {"position", Obj({{"x", N(ex + 300)}, {"y", N(ey)}})}, {"data", Obj({{"targetLabel", S("end")}})},
                        {"scriptId", S(endScript)}}));
        link(id, jp);
      }
      ++linked;
    }
  }

  // Each chapter starts at its first lesson.
  for (const auto& sid : scriptOrder) {
    std::string ss;
    for (const Json& n : nodes.items())
      if (n["type"].str() == "scriptStart" && n["scriptId"].str() == sid) {
        ss = n["id"].str();
        break;
      }
    const Lesson* first = nullptr;
    for (const auto& l : lessons)
      if (scriptOfNode(labelNode[l.label]) == sid) {
        first = &l;
        break;
      }
    if (!ss.empty() && first && outgoing(ss).empty()) link(ss, labelNode[first->label]);
  }

  // Main script: the lesson menu (label tutorials) is replaced by a switch to the first chapter.
  auto menuIt = labelNode.find("tutorials");
  std::string firstScript = scriptOfNode(labelNode[lessons[0].label]);
  if (menuIt != labelNode.end() && scriptOfNode(menuIt->second) == mainId) {
    std::string menuId = menuIt->second;
    std::unordered_set<std::string> doomed;
    std::vector<std::string> stack{menuId};
    while (!stack.empty()) {
      std::string id = stack.back();
      stack.pop_back();
      if (doomed.count(id)) continue;
      Json* n = findNode(id);
      if (!n || ((*n)["type"].str() == "start" && id != menuId)) continue;
      doomed.insert(id);
      for (const auto& t : outgoing(id)) stack.push_back(t);
    }
    Json* menu = findNode(menuId);
    std::string sw = newId("sw");
    Json pos = (*menu)["position"];
    nodes.push(Obj({{"id", S(sw)}, {"type", S("scriptSwitch")}, {"position", pos}, {"data", Obj({{"targetScriptId", S(firstScript)}})}, {"scriptId", S(mainId)}}));
    Json kept = Json::Array();
    for (Json& e : edges.items()) {
      if (doomed.count(e["source"].str())) continue;
      if (doomed.count(e["target"].str())) e.set("target", S(sw));
      kept.push(e);
    }
    edges = std::move(kept);
    Json keptNodes = Json::Array();
    for (const Json& n : nodes.items())
      if (!doomed.count(n["id"].str())) keptNodes.push(n);
    nodes = std::move(keptNodes);
  }

  // Order and name the chapters after their lessons.
  auto titleOf = [&](const std::string& sid) {
    std::vector<const Lesson*> own;
    for (const auto& l : lessons)
      if (scriptOfNode(labelNode[l.label]) == sid) own.push_back(&l);
    std::string section = !own.empty() && !own[0]->section.empty() ? own[0]->section + " · " : "";
    if (own.size() > 1) return section + own[0]->title + " ~ " + own.back()->title;
    return section + (own.empty() ? "" : own[0]->title);
  };
  Json ordered = Json::Array();
  const Json& scripts = project["scripts"];
  ordered.push(scripts[size_t(0)]);
  for (size_t i = 0; i < scriptOrder.size(); ++i) {
    for (const Json& s : scripts.items())
      if (s["id"].str() == scriptOrder[i]) {
        Json c = s;
        char num[8];
        snprintf(num, sizeof num, "%02zu", i + 1);
        c.set("title", S(std::string(num) + ". " + titleOf(scriptOrder[i])));
        ordered.push(c);
      }
  }
  for (size_t i = 1; i < scripts.size(); ++i)
    if (std::find(scriptOrder.begin(), scriptOrder.end(), scripts[i]["id"].str()) == scriptOrder.end()) ordered.push(scripts[i]);
  for (Json& n : nodes.items())
    if (n["type"].str() == "scriptStart") {
      std::string title;
      for (const Json& s : ordered.items())
        if (s["id"].str() == n["scriptId"].str()) title = s["title"].str();
      n.find("data")->set("title", S(title));
    }

  Json out = project;
  out.set("scripts", ordered);
  out.set("nodes", nodes);
  out.set("edges", edges);
  if (linkedOut) *linkedOut = linked;
  return out;
}

// ---------------------------------------------------------------------------------------------------
// RenNode Studio tutorial project

void CopyTutorialAssets(const std::wstring& sdkPath, const std::wstring& projectDir) {
  static const std::pair<const char*, const char*> kAssets[] = {
      {"images/eileen happy.png", "assets/characters/eileen_happy.png"},
      {"images/eileen vhappy.png", "assets/characters/eileen_vhappy.png"},
      {"images/eileen concerned.png", "assets/characters/eileen_concerned.png"},
      {"images/lucy happy.png", "assets/characters/lucy_happy.png"},
      {"images/lucy mad.png", "assets/characters/lucy_mad.png"},
      {"images/bg washington.jpg", "assets/bg/washington.jpg"},
      {"images/bg whitehouse.jpg", "assets/bg/whitehouse.jpg"},
      {"images/bg cave.jpg", "assets/bg/cave.jpg"},
      {"sunflower-slow-drag.ogg", "assets/audio/sunflower-slow-drag.ogg"},
      {"renpyallstars.ogg", "assets/audio/renpyallstars.ogg"},
      {"punch.opus", "assets/audio/punch.opus"},
      {"tower_clock.ogg", "assets/audio/tower_clock.ogg"},
      {"oa4_launch.webm", "assets/video/oa4_launch.webm"},
  };
  std::wstring src = sdkPath + L"\\tutorial\\game\\";
  for (const auto& a : kAssets) {
    std::wstring from = src + ToBack(W(a.first));
    if (!FileExists(from)) continue;
    std::wstring to = projectDir + L"\\" + ToBack(W(a.second));
    SHCreateDirectoryExW(nullptr, to.substr(0, to.find_last_of(L'\\')).c_str(), nullptr);
    CopyFileW(from.c_str(), to.c_str(), FALSE);
  }
}

namespace {
constexpr int kCol = 300, kRow = 190, kPerRow = 7;

std::string B36(int v) {
  if (!v) return "0";
  std::string s;
  for (; v; v /= 36) s.insert(s.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36]);
  return s;
}

struct Builder {
  Json nodes = Json::Array(), edges = Json::Array();
  int e = 0;
  void link(const std::string& s, const std::string& t, const Json& handle) {
    edges.push(Obj({{"id", S("te_" + B36(e++))}, {"source", S(s)}, {"target", S(t)}, {"sourceHandle", handle}}));
  }
};

// Lays nodes out left to right in rows and links them in order; branches go on the rows below.
struct Lane {
  Builder* b;
  std::string scriptId, prefix;
  int col = 0, row = 0, seq = 0;
  std::vector<std::string> prev;
  std::vector<Json> prevHandle;
  Lane(Builder* builder, std::string sid, int startRow, std::string pre) : b(builder), scriptId(std::move(sid)), prefix(std::move(pre)), row(startRow) {}

  Json place() {
    Json pos = Obj({{"x", N(80 + col * kCol)}, {"y", N(80 + row * kRow)}});
    if (++col >= kPerRow) {
      col = 0;
      row += 1;
    }
    return pos;
  }
  Lane& from(const std::string& id, const Json& handle = Json()) {
    prev = {id};
    prevHandle = {handle};
    return *this;
  }
  std::string add(const std::string& type, const Json& data) {
    std::string id = prefix + "_" + B36(seq++);
    b->nodes.push(Obj({{"id", S(id)}, {"type", S(type)}, {"position", place()}, {"data", data}, {"scriptId", S(scriptId)}}));
    for (size_t i = 0; i < prev.size(); ++i) b->link(prev[i], id, prevHandle[i]);
    bool terminal = type == "jump" || type == "end" || type == "scriptSwitch";
    prev = terminal ? std::vector<std::string>{} : std::vector<std::string>{id};
    prevHandle = {Json()};
    return id;
  }
  std::string loose(const std::string& type, const Json& data) {
    std::string id = prefix + "_" + B36(seq++);
    b->nodes.push(Obj({{"id", S(id)}, {"type", S(type)}, {"position", place()}, {"data", data}, {"scriptId", S(scriptId)}}));
    return id;
  }
  std::string say(const Json& speaker, const std::string& text, std::initializer_list<std::pair<const char*, Json>> extra = {}) {
    Json d = Obj({{"speakerId", speaker}, {"text", S(text)}});
    for (const auto& kv : extra) d.set(kv.first, kv.second);
    return add("dialogue", d);
  }
  struct Branch {
    std::string handle;
    std::function<void(Lane&)> build;
  };
  // Each branch builds on its own row below; every open end joins the node added next on this lane.
  void branch(const std::string& fromId, const std::vector<Branch>& branches) {
    std::vector<std::string> ends;
    std::vector<Json> handles;
    int baseCol = col;
    int r = row + 1;
    for (const auto& br : branches) {
      Lane lane(b, scriptId, r, prefix + "b" + std::to_string(seq++));
      lane.col = baseCol;
      lane.from(fromId, S(br.handle));
      br.build(lane);
      ends.insert(ends.end(), lane.prev.begin(), lane.prev.end());
      handles.insert(handles.end(), lane.prevHandle.begin(), lane.prevHandle.end());
      r = std::max(lane.row, r) + 1;
    }
    row = r;
    col = 0;
    prev = ends;
    prevHandle = handles;
  }
};

std::string T(const char* ko) { return TrU8(ko); }
std::string T1(const char* ko, const std::string& arg) { return Narrow(tx(ko, {Widen(arg)})); }
}  // namespace

Json CreateStudioTutorialProject(const std::string& id, const std::string& name, const std::string& sdkPath, const std::string& now) {
  Json p = CreateBlankProject(id, name, now, sdkPath);
  Json star = CreateStarGuiPreset();
  std::string starId = star["id"].str();
  p.find("uiPresets")->push(star);
  std::string defaultPreset = p["uiPresets"][size_t(0)]["id"].str();
  std::string mainId = p["scripts"][size_t(0)]["id"].str();
  Json s1 = Obj({{"id", S("script_tut01")}, {"fileName", S("tutorial_01.rpy")}, {"title", S(T("01. 각 노드 설명"))}});
  Json s2 = Obj({{"id", S("script_tut02")}, {"fileName", S("tutorial_02.rpy")}, {"title", S(T("02. 간단한 노드 활용"))}});
  Json s3 = Obj({{"id", S("script_tut03")}, {"fileName", S("tutorial_03.rpy")}, {"title", S(T("03. 심화 과정"))}});
  p.find("scripts")->push(s1);
  p.find("scripts")->push(s2);
  p.find("scripts")->push(s3);

  const std::string E = "char_eileen", L = "char_lucy";
  auto sprite = [](const std::string& ch, const std::string& expr, const std::string& file) {
    return Obj({{"id", S(ch + "_" + expr)}, {"outfit", S(T("기본복"))}, {"pose", S(T("기본"))}, {"expression", S(expr)}, {"filePath", S(file)}, {"tags", Json::Array()}});
  };
  p.set("characters", Arr({Obj({{"id", S(E)},
                                {"displayName", S(T("에일린"))},
                                {"codeId", S("e")},
                                {"nameColor", S("#c8ffc8")},
                                {"sprites", Arr({sprite(E, "happy", "assets/characters/eileen_happy.png"), sprite(E, "vhappy", "assets/characters/eileen_vhappy.png"),
                                                 sprite(E, "concerned", "assets/characters/eileen_concerned.png")})}}),
                           Obj({{"id", S(L)},
                                {"displayName", S(T("루시"))},
                                {"codeId", S("l")},
                                {"nameColor", S("#ffc8c8")},
                                {"sprites", Arr({sprite(L, "happy", "assets/characters/lucy_happy.png"), sprite(L, "mad", "assets/characters/lucy_mad.png")})}})}));
  p.set("backgrounds", Arr({Obj({{"id", S("bg_washington")}, {"name", S("washington")}, {"folder", S(T("기타"))}, {"tags", Json::Array()}, {"filePath", S("assets/bg/washington.jpg")}}),
                            Obj({{"id", S("bg_whitehouse")}, {"name", S("whitehouse")}, {"folder", S(T("기타"))}, {"tags", Json::Array()}, {"filePath", S("assets/bg/whitehouse.jpg")}}),
                            Obj({{"id", S("bg_cave")}, {"name", S("cave")}, {"folder", S(T("기타"))}, {"tags", Json::Array()}, {"filePath", S("assets/bg/cave.jpg")}})}));
  p.set("audio",
        Arr({Obj({{"id", S("au_sunflower")}, {"name", S("Sunflower Slow Drag")}, {"category", S("bgm")}, {"folder", S("BGM")}, {"tags", Json::Array()}, {"filePath", S("assets/audio/sunflower-slow-drag.ogg")}}),
             Obj({{"id", S("au_allstars")}, {"name", S("Ren'Py All Stars")}, {"category", S("bgm")}, {"folder", S("BGM")}, {"tags", Json::Array()}, {"filePath", S("assets/audio/renpyallstars.ogg")}}),
             Obj({{"id", S("au_punch")}, {"name", S("punch")}, {"category", S("sfx")}, {"folder", S("SFX")}, {"tags", Json::Array()}, {"filePath", S("assets/audio/punch.opus")}}),
             Obj({{"id", S("au_clock")}, {"name", S("tower clock")}, {"category", S("voice")}, {"folder", S("Voice")}, {"tags", Json::Array()}, {"filePath", S("assets/audio/tower_clock.ogg")}})}));
  p.set("videos", Arr({Obj({{"id", S("vid_launch")}, {"name", S("oa4_launch")}, {"folder", S(T("컷신"))}, {"filePath", S("assets/video/oa4_launch.webm")}})}));
  p.set("variables", Arr({Obj({{"name", S("affection")}, {"type", S("number")}, {"defaultValue", N(0)}, {"description", S(T("에일린의 호감도"))}}),
                          Obj({{"name", S("met_eileen")}, {"type", S("boolean")}, {"defaultValue", B(false)}}),
                          Obj({{"name", S("tries")}, {"type", S("number")}, {"defaultValue", N(0)}, {"description", S(T("퀴즈 시도 횟수"))}}),
                          Obj({{"name", S("player_name")}, {"type", S("string")}, {"defaultValue", S(T("여행자"))}}),
                          Obj({{"name", S("tutorial_clears")}, {"type", S("number")}, {"defaultValue", N(0)}, {"persistent", B(true)}, {"description", S(T("튜토리얼을 끝까지 본 횟수"))}})}));

  Builder b;
  // Code nodes speak through the names the compiler gives the characters (ch_e …).
  IdentMaps maps = BuildIdentMaps(p);
  std::string eCode = maps.charCode.count(E) ? maps.charCode[E] : "e";
  const std::string* tv = maps.var("tries");
  std::string triesVar = tv ? *tv : "tries";
  auto xOf = [](const std::string& preset) {
    if (preset == "left1") return 0.1;
    if (preset == "left2") return 0.24;
    if (preset == "left3") return 0.37;
    if (preset == "right1") return 0.63;
    if (preset == "right2") return 0.76;
    if (preset == "right3") return 0.9;
    return 0.5;
  };
  auto show = [&](const std::string& ch, const std::string& expr, const std::string& preset = "center", const std::string& transition = "dissolve") {
    return Obj({{"action", S("show")}, {"characterId", S(ch)}, {"spriteId", S(ch + "_" + expr)}, {"positionPreset", S(preset)}, {"xalign", N(xOf(preset))}, {"yalign", N(1)},
                {"flipX", B(false)}, {"scale", N(1)}, {"transition", S(transition)}});
  };
  auto move = [&](const std::string& ch, const std::string& preset) {
    return Obj({{"characterId", S(ch)}, {"positionPreset", S(preset)}, {"xalign", N(xOf(preset))}, {"yalign", N(1)}, {"flipX", B(false)}, {"scale", N(1)}, {"duration", N(0.5)},
                {"easing", S("ease")}});
  };
  auto op = [](const std::string& oid, const std::string& variable, const std::string& oper, const Json& value, const std::string& valueType = "number", bool persistent = false) {
    return Obj({{"id", S(oid)}, {"variable", S(variable)}, {"valueType", S(valueType)}, {"operator", S(oper)}, {"value", value}, {"persistent", B(persistent)}});
  };
  auto cond = [](const std::string& variable, const std::string& oper, double value) {
    return Obj({{"variable", S(variable)}, {"operator", S(oper)}, {"valueType", S("number")}, {"value", N(value)}, {"persistent", B(false)}});
  };
  auto opt = [](const std::string& oid, const std::string& text) { return Obj({{"id", S(oid)}, {"text", S(text)}}); };
  auto back = [&](Lane& lane, const std::string& text) {
    lane.say(S(E), text);
    lane.add("jump", Obj({{"targetLabel", S("tutorial_menu")}}));
  };
  auto bg = [](const std::string& id, const std::string& tr, double dur) {
    return Obj({{"bgId", S(id)}, {"fallbackColor", S("#111827")}, {"transition", S(tr)}, {"duration", N(dur)}});
  };
  auto label = [](const std::string& name, const std::string& title) { return Obj({{"labelName", S(name)}, {"title", S(title)}, {"isEntry", B(false)}}); };
  Json e = S(E), l = S(L);

  // ---- main: welcome and lesson menu
  Lane main(&b, mainId, 0, "tm");
  main.from("n_start");
  main.add("bg", bg("bg_washington", "dissolve", 0.8));
  main.add("bgm", Obj({{"action", S("play")}, {"audioId", S("au_sunflower")}, {"fadeIn", N(1)}, {"fadeOut", N(0.5)}, {"volume", N(0.7)}, {"loop", B(true)}}));
  main.add("character", show(E, "vhappy"));
  main.say(e, T("렌노드 스튜디오에 오신 걸 환영해요! 저는 안내를 맡은 에일린이에요."));
  main.say(e, T("이 튜토리얼은 전부 노드로 만들어져 있어요. 노드 에디터에서 노드를 하나씩 눌러 보면 어떻게 만들었는지 볼 수 있어요."));
  main.add("start", label("tutorial_menu", T("과정 선택 메뉴")));
  main.add("character", show(E, "happy"));
  std::string menu = main.add("choice", Obj({{"promptText", S(T("어떤 과정을 볼까요?"))},
                                             {"speakerId", e},
                                             {"options", Arr({opt("m1", T("01. 각 노드 설명")), opt("m2", T("02. 간단한 노드 활용")), opt("m3", T("03. 심화 과정")), opt("m4", T("튜토리얼 끝내기"))})}}));
  main.branch(menu, {{"opt-m1", [&](Lane& ln) { ln.add("scriptSwitch", Obj({{"targetScriptId", S("script_tut01")}})); }},
                     {"opt-m2", [&](Lane& ln) { ln.add("scriptSwitch", Obj({{"targetScriptId", S("script_tut02")}})); }},
                     {"opt-m3", [&](Lane& ln) { ln.add("scriptSwitch", Obj({{"targetScriptId", S("script_tut03")}})); }},
                     {"opt-m4", [&](Lane& ln) {
                        ln.add("character", show(E, "vhappy"));
                        ln.say(e, T("수고하셨어요. 이제 직접 노드를 이어 붙여 나만의 이야기를 만들어 보세요!"));
                        ln.add("end", Obj({{"endingTitle", S(T("튜토리얼 끝"))}}));
                      }}});

  // ---- 01: each node
  Json ss1 = CreateScriptStartNode("script_tut01", s1["title"].str());
  b.nodes.push(ss1);
  Lane a(&b, "script_tut01", 0, "t1");
  a.col = 1;
  a.from(ss1["id"].str());
  a.say(e, T("01 과정에서는 노드를 하나씩 소개할게요. 지금 보이는 대사가 바로 텍스트 노드예요."));
  a.say(e, T("{b}굵게{/b}, {color=#ff5c77}색깔{/color}, {size=+8}크기{/size}처럼 글자 효과도 넣을 수 있어요. 대사 입력칸에서 @를 눌러 보세요."));
  a.say(e, T("NVL 모드 제어 노드는 화면 전체에 소설처럼 글을 쌓는 방식을 켜고 끄고 비워요."));
  a.add("nvlMode", Obj({{"action", S("show")}}));
  a.say(Json(), T("이렇게 화면 전체에 글이 한 줄씩 쌓여요."), {{"nvl", B(true)}});
  a.say(Json(), T("긴 독백이나 편지를 보여 줄 때 좋아요."), {{"nvl", B(true)}});
  a.add("nvlMode", Obj({{"action", S("clear")}}));
  a.add("nvlMode", Obj({{"action", S("hide")}}));
  a.say(e, T("선택지 노드는 플레이어가 고른 답에 따라 이야기를 나눠요."));
  std::string ch1 = a.add("choice", Obj({{"promptText", S(T("산과 바다 중 어디가 좋아요?"))}, {"speakerId", e}, {"options", Arr({opt("c1", T("산")), opt("c2", T("바다"))})}}));
  a.branch(ch1, {{"opt-c1", [&](Lane& ln) { ln.say(e, T("산을 골랐군요. 갈래마다 다른 노드를 이어 붙이면 돼요.")); }},
                 {"opt-c2", [&](Lane& ln) { ln.say(e, T("바다를 골랐군요. 갈래마다 다른 노드를 이어 붙이면 돼요.")); }}});
  a.say(e, T("텍스트 입력 노드는 플레이어가 쓴 글을 변수에 저장해요."));
  a.add("input", Obj({{"prompt", S(T("이름을 알려 주세요."))}, {"variable", S("player_name")}, {"defaultValue", S(T("여행자"))}, {"maxLength", N(14)}}));
  a.say(e, T("반가워요, [player_name] 님! 대사에 [변수 이름]을 쓰면 저장한 값이 들어가요."));
  a.say(e, T("이벤트 노드는 변수 값을 바꿔요. 지금 호감도(affection)를 1 올릴게요."));
  a.add("event", Obj({{"title", S(T("호감도 +1"))}, {"operations", Arr({op("o1", "affection", "+=", N(1))})}}));
  a.say(e, T("IF 조건 노드는 변수 값에 따라 길을 나눠요."));
  std::string if1 = a.add("if", Obj({{"title", S(T("호감도 1 이상?"))}, {"condition", cond("affection", ">=", 1)}}));
  a.branch(if1, {{"true", [&](Lane& ln) { ln.say(e, T("호감도가 1 이상이라 이 대사가 나왔어요.")); }},
                 {"false", [&](Lane& ln) { ln.say(e, T("호감도가 아직 0이라 이 대사가 나왔어요.")); }}});
  a.say(e, T("BGM 노드는 배경음악을 시작·교체·중지해요. 음악을 바꿔 볼게요."));
  a.add("bgm", Obj({{"action", S("swap")}, {"audioId", S("au_allstars")}, {"fadeIn", N(1)}, {"fadeOut", N(1)}, {"volume", N(0.7)}, {"loop", B(true)}}));
  a.say(e, T("효과음 노드는 배경음악을 그대로 둔 채 소리를 한 번 재생해요."));
  a.add("sfx", Obj({{"audioId", S("au_punch")}, {"volume", N(0.9)}, {"loop", B(false)}}));
  a.say(e, T("보이스 노드는 캐릭터 음성 채널로 재생하고, 다음 대사로 넘어가면 멈춰요. 여기서는 시계 소리로 대신할게요."));
  a.add("voice", Obj({{"action", S("play")}, {"audioId", S("au_clock")}, {"volume", N(1)}}));
  a.say(e, T("들렸나요? 이 대사를 넘기면 보이스가 멈춰요."));
  a.say(e, T("캐릭터 노드는 캐릭터를 등장시키거나 퇴장시켜요. 친구를 불러 볼게요."));
  a.add("characterMove", move(E, "left2"));
  a.add("character", show(L, "happy", "right2"));
  a.say(l, T("안녕! 나는 루시야. 캐릭터 노드로 등장했어."));
  a.say(e, T("캐릭터 애니메이션 노드는 점프나 흔들기 같은 움직임을 반복해요."));
  a.add("characterAnim", Obj({{"characterId", l}, {"animation", S("jump")}, {"repeatCount", N(2)}, {"duration", N(0.18)}, {"intensity", N(44)}}));
  a.say(e, T("캐릭터 이동 노드는 위치를 부드럽게 옮겨요. 방금 제가 왼쪽으로 옮겨 간 것도 이 노드예요."));
  {
    Json hide = show(L, "happy", "right2");
    hide.set("action", S("hide"));  // { ...show(), action: 'hide' } keeps the key in place
    a.add("character", hide);
  }
  a.add("characterMove", move(E, "center"));
  a.say(e, T("배경 노드는 배경을 바꾸고 전환 효과를 줘요."));
  a.add("bg", bg("bg_whitehouse", "fadeout", 0.8));
  a.say(e, T("화면 연출 노드는 화면을 흔들거나 번쩍이게 해요."));
  a.add("cameraEffect", Obj({{"effect", S("vpunch")}, {"zoom", N(1.2)}, {"duration", N(0.45)}}));
  a.say(e, T("대기 노드는 정한 시간만큼 멈춰요. 1초 기다릴게요."));
  a.add("pause", Obj({{"seconds", N(1)}, {"hard", B(false)}}));
  a.say(e, T("알림 팝업 노드는 화면 위쪽에 짧은 메시지를 띄워요."));
  a.add("notify", Obj({{"message", S(T("알림 팝업 예시예요!"))}}));
  a.say(e, T("비디오 컷신 노드는 webm 영상을 재생해요. 클릭하면 건너뛸 수 있어요."));
  a.add("video", Obj({{"videoId", S("vid_launch")}}));
  a.say(e, T("UI 변경 노드는 GUI 프리셋을 바꿔요. 별빛 대화창으로 바꿔 볼게요."));
  a.add("uiChange", Obj({{"presetId", S(starId)}}));
  a.say(e, T("대화창 모양이 바뀌었죠? 원래대로 돌려 놓을게요."));
  a.add("uiChange", Obj({{"presetId", S(defaultPreset)}}));
  a.say(e, T("라벨 노드는 이름을 붙인 지점이고, 점프 노드는 그 라벨로 바로 이동해요."));
  a.add("jump", Obj({{"targetLabel", S("tut01_after_jump")}}));
  a.add("start", label("tut01_after_jump", T("점프 도착 지점")));
  a.say(e, T("점프 노드로 이 라벨까지 건너왔어요."));
  a.say(e, T("서브루틴 호출 노드는 라벨을 실행한 뒤 원래 자리로 돌아와요."));
  a.add("call", Obj({{"targetLabel", S("tut01_wave")}}));
  a.say(e, T("서브루틴에서 돌아왔어요!"));
  a.say(e, T("코드 노드는 Ren'Py 코드를 그대로 실행해요. 노드로 없는 기능도 쓸 수 있어요."));
  a.add("code", Obj({{"title", S(T("알림 코드"))}, {"code", S("$ renpy.notify(" + Quote(T("코드 노드가 실행됐어요")) + ")")}}));
  a.say(e, T("메모 노드는 작업용 메모라서 게임에는 나오지 않아요. 노드 에디터에서 이 근처의 메모를 찾아보세요."));
  a.loose("memo", Obj({{"title", S(T("메모 노드 예시"))}, {"content", S(T("메모 노드는 코드에 들어가지 않아요. 장면 설명이나 할 일을 적어 두세요."))}, {"color", S("apricot")}}));
  a.say(e, T("스크립트 전환 노드는 다른 챕터의 시작 지점으로 이동하고, 종료 노드는 게임을 끝내거나 서브루틴에서 돌아가요."));
  a.add("bg", bg("bg_washington", "dissolve", 0.6));
  back(a, T("01 과정을 마쳤어요. 과정 선택 메뉴로 돌아갈게요."));
  Lane sub1(&b, "script_tut01", a.row + 2, "t1s");
  sub1.add("start", label("tut01_wave", T("손 흔들기 서브루틴")));
  sub1.add("characterAnim", Obj({{"characterId", e}, {"animation", S("sway")}, {"repeatCount", N(2)}, {"duration", N(0.25)}, {"intensity", N(30)}}));
  sub1.say(e, T("(서브루틴 안에서 손을 흔드는 중이에요.)"));
  sub1.add("end", Obj({{"endingTitle", S(T("서브루틴 끝 (return)"))}}));

  // ---- 02: a short scene
  Json ss2 = CreateScriptStartNode("script_tut02", s2["title"].str());
  b.nodes.push(ss2);
  Lane c(&b, "script_tut02", 0, "t2");
  c.col = 1;
  c.from(ss2["id"].str());
  c.add("bg", bg("bg_washington", "dissolve", 0.6));
  c.add("character", show(E, "happy"));
  c.say(e, T("02 과정에서는 노드를 엮어 짧은 장면을 만들어 볼게요. 각 노드가 어떻게 이어져 있는지 살펴보세요."));
  c.add("input", Obj({{"prompt", S(T("당신의 이름은?"))}, {"variable", S("player_name")}, {"defaultValue", S(T("여행자"))}, {"maxLength", N(14)}}));
  c.add("event", Obj({{"title", S(T("첫 만남 기록"))}, {"operations", Arr({op("o2", "met_eileen", "=", B(true), "boolean"), op("o3", "affection", "=", N(0))})}}));
  c.say(e, T("[player_name] 님, 오늘은 뭘 할까요?"));
  std::string ch2 = c.add("choice", Obj({{"promptText", S("")}, {"speakerId", Json()}, {"options", Arr({opt("w1", T("같이 산책하자")), opt("w2", T("그냥 쉬자"))})}}));
  c.branch(ch2, {{"opt-w1",
                  [&](Lane& ln) {
                    ln.add("event", Obj({{"title", S(T("호감도 +2"))}, {"operations", Arr({op("o4", "affection", "+=", N(2))})}}));
                    ln.add("characterAnim", Obj({{"characterId", e}, {"animation", S("bounce")}, {"repeatCount", N(2)}, {"duration", N(0.2)}, {"intensity", N(36)}}));
                    ln.say(e, T("좋아요! 같이 걸어요."));
                  }},
                 {"opt-w2", [&](Lane& ln) {
                    ln.add("event", Obj({{"title", S(T("호감도 +1"))}, {"operations", Arr({op("o5", "affection", "+=", N(1))})}}));
                    ln.say(e, T("그것도 좋죠. 잠깐 쉬어 가요."));
                  }}});
  std::string if2 = c.add("if", Obj({{"title", S(T("호감도 2 이상?"))}, {"condition", cond("affection", ">=", 2)}}));
  c.branch(if2, {{"true",
                  [&](Lane& ln) {
                    ln.add("notify", Obj({{"message", S(T("에일린의 호감도가 크게 올랐다!"))}}));
                    ln.add("character", show(E, "vhappy"));
                    ln.say(e, T("오늘 정말 즐거웠어요, [player_name] 님!"));
                  }},
                 {"false", [&](Lane& ln) { ln.say(e, T("다음에는 같이 산책해요.")); }}});
  c.add("character", show(E, "happy"));
  c.say(e, T("입력, 변수, 선택지, 조건을 이렇게 엮으면 플레이어마다 다른 장면이 돼요."));
  back(c, T("02 과정을 마쳤어요. 과정 선택 메뉴로 돌아갈게요."));

  // ---- 03: advanced
  Json ss3 = CreateScriptStartNode("script_tut03", s3["title"].str());
  b.nodes.push(ss3);
  Lane d(&b, "script_tut03", 0, "t3");
  d.col = 1;
  d.from(ss3["id"].str());
  d.add("bg", bg("bg_cave", "fadeout", 0.8));
  d.add("character", show(E, "happy"));
  d.say(e, T("03 과정은 심화예요. 먼저 라벨과 점프로 정답을 맞힐 때까지 반복하는 퀴즈를 만들어요."));
  d.add("event", Obj({{"title", S(T("시도 횟수 초기화"))}, {"operations", Arr({op("o6", "tries", "=", N(0))})}}));
  d.add("start", label("quiz_loop", T("퀴즈 반복 지점")));
  std::string q = d.add("choice", Obj({{"promptText", S(T("렌파이에서 다른 라벨로 이동하는 명령은 무엇일까요?"))}, {"speakerId", e}, {"options", Arr({opt("q1", "show"), opt("q2", "jump")})}}));
  d.branch(q, {{"opt-q1",
                [&](Lane& ln) {
                  ln.add("event", Obj({{"title", S(T("시도 +1"))}, {"operations", Arr({op("o7", "tries", "+=", N(1))})}}));
                  ln.add("character", show(E, "concerned"));
                  ln.say(e, T("아쉬워요. 점프 노드로 퀴즈 처음으로 돌아갈게요."));
                  ln.add("jump", Obj({{"targetLabel", S("quiz_loop")}}));
                }},
               {"opt-q2", [&](Lane& ln) {
                  ln.add("character", show(E, "vhappy"));
                  ln.say(e, T("정답이에요!"));
                }}});
  d.say(e, T("코드 노드에서는 조건문 같은 Ren'Py 문법을 직접 쓸 수 있어요."));
  d.add("code", Obj({{"title", S(T("한 번에 맞혔는지 확인"))},
                     {"code", S("if " + triesVar + " == 0:\n    " + eCode + " " + Quote(T("한 번에 맞혔네요. 대단해요!")) + "\nelse:\n    " + eCode + " " +
                                Quote(T1("[{0}]번 틀렸지만 결국 맞혔어요.", triesVar)))}}));
  d.say(e, T("선택지 항목에는 조건을 걸 수 있어요. 아래 첫 번째 선택지는 호감도가 1 이상일 때만 보여요."));
  std::string q2 = d.add("choice", Obj({{"promptText", S(T("하나를 골라 주세요."))},
                                        {"speakerId", e},
                                        {"options", Arr({Obj({{"id", S("b1")}, {"text", S(T("비밀 이야기 듣기"))}, {"hasCondition", B(true)}, {"condition", cond("affection", ">=", 1)}}),
                                                         opt("b2", T("다음으로 넘어가기"))})}}));
  d.branch(q2, {{"opt-b1", [&](Lane& ln) { ln.say(e, T("호감도를 올린 사람에게만 보이는 선택지였어요. 고마워요!")); }},
                {"opt-b2", [&](Lane& ln) { ln.say(e, T("좋아요, 다음으로 가요.")); }}});
  d.say(e, T("서브루틴은 여러 번 불러 쓸 수 있어요. 같은 응원 서브루틴을 두 번 호출할게요."));
  d.add("call", Obj({{"targetLabel", S("tut03_cheer")}}));
  d.add("call", Obj({{"targetLabel", S("tut03_cheer")}}));
  d.say(e, T("영구 변수는 게임을 다시 시작해도 남아요. 튜토리얼을 끝까지 본 횟수를 하나 올릴게요."));
  d.add("event", Obj({{"title", S(T("완주 횟수 +1 (영구)"))}, {"operations", Arr({op("o8", "tutorial_clears", "+=", N(1), "number", true)})}}));
  d.say(e, T("지금까지 이 과정을 [tutorial_clears]번 끝까지 봤어요."));
  d.say(e, T("코드 닥터 버튼을 누르면 노드와 코드의 오타나 문법 실수를 찾아 줘요. 직접 만들 때 꼭 써 보세요."));
  d.add("bg", bg("bg_washington", "dissolve", 0.6));
  back(d, T("모든 과정을 마쳤어요! 과정 선택 메뉴로 돌아갈게요."));
  Lane sub3(&b, "script_tut03", d.row + 2, "t3s");
  sub3.add("start", label("tut03_cheer", T("응원 서브루틴")));
  sub3.add("sfx", Obj({{"audioId", S("au_punch")}, {"volume", N(0.7)}, {"loop", B(false)}}));
  sub3.add("characterAnim", Obj({{"characterId", e}, {"animation", S("jump")}, {"repeatCount", N(1)}, {"duration", N(0.18)}, {"intensity", N(40)}}));
  sub3.say(e, T("힘내요!"));
  sub3.add("end", Obj({{"endingTitle", S(T("서브루틴 끝 (return)"))}}));

  // Replace the blank project's sample line with the tutorial graph (keep the fixed game start node).
  Json nodes = Json::Array();
  for (const Json& n : p["nodes"].items())
    if (n["id"].str() == "n_start") nodes.push(n);
  for (const Json& n : b.nodes.items()) nodes.push(n);
  p.set("nodes", nodes);
  p.set("edges", b.edges);
  p.find("settings")->set("gameTitle", S(name));
  return p;
}
