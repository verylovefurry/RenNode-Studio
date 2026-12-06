#include "Project.h"

#include <windows.h>

#include <random>

#include "ProjectDefaults.h"
#include "Utf.h"

namespace {
constexpr size_t kHistoryLimit = 50;
constexpr unsigned long long kMergeMs = 900;

unsigned long long NowMs() {
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER u{ft.dwLowDateTime, ft.dwHighDateTime};
  return (u.QuadPart - 116444736000000000ULL) / 10000ULL;  // since 1970-01-01
}
}  // namespace

std::string NowIso() {
  SYSTEMTIME t;
  GetSystemTime(&t);
  char buf[32];
  snprintf(buf, sizeof buf, "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
  return buf;
}

std::string Base36Now() {
  unsigned long long v = NowMs();
  if (v == 0) return "0";
  std::string out;
  while (v) {
    out.insert(out.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36]);
    v /= 36;
  }
  return out;
}

std::string RandomBase36(int chars) {
  thread_local std::mt19937 rng(static_cast<unsigned>(NowMs()) ^ GetCurrentThreadId());
  std::string out;
  for (int i = 0; i < chars; ++i) out += "0123456789abcdefghijklmnopqrstuvwxyz"[rng() % 36];
  return out;
}

bool WriteProjectFile(const std::wstring& dir, const Json& project) {
  // Write to a temp file first so a crash mid-write cannot corrupt project.json.
  std::wstring tmp = dir + L"\\project.json.tmp";
  if (!WriteFileUtf8(tmp, project.Dump(2))) return false;
  return MoveFileExW(tmp.c_str(), (dir + L"\\project.json").c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool ProjectDoc::open(const std::wstring& projectsRoot, const std::wstring& id) {
  std::wstring dir = projectsRoot + L"\\" + id;
  std::string text;
  Json j;
  if (!ReadFileUtf8(dir + L"\\project.json", text) || !Json::Parse(text, j) || !j.isObject()) return false;
  bool changed = NormalizeProject(j);
  json_ = std::move(j);
  dir_ = dir;
  id_ = id;
  open_ = true;
  dirty_ = false;
  undo_.clear();
  redo_.clear();
  guiUndo_.clear();
  guiRedo_.clear();
  lastKey_.clear();
  // Like the Electron app, a project migrated on open is written back right away.
  if (changed) WriteProjectFile(dir_, json_);
  return true;
}

bool ProjectDoc::save() {
  if (!open_) return false;
  json_.set("updatedAt", Json::String(NowIso()));
  bool ok = WriteProjectFile(dir_, json_);
  if (ok) dirty_ = false;
  return ok;
}

ProjectDoc::Snap ProjectDoc::snap() const { return {json_["nodes"], json_["edges"], json_["scripts"]}; }

void ProjectDoc::restore(const Snap& s) {
  json_.set("nodes", s.nodes);
  json_.set("edges", s.edges);
  json_.set("scripts", s.scripts);
}

bool ProjectDoc::shouldRecord(const std::string& coalesceKey) {
  unsigned long long now = NowMs();
  bool merge = !coalesceKey.empty() && coalesceKey == lastKey_ && now - lastAt_ < kMergeMs;
  lastKey_ = coalesceKey;
  lastAt_ = now;
  return !merge;
}

void ProjectDoc::pushHistory(const std::string& coalesceKey) {
  if (!shouldRecord(coalesceKey)) return;
  undo_.push_back(snap());
  if (undo_.size() > kHistoryLimit) undo_.erase(undo_.begin());
  redo_.clear();
}

void ProjectDoc::pushGuiHistory(const std::string& coalesceKey) {
  if (!shouldRecord(coalesceKey)) return;
  guiUndo_.push_back({json_["uiPresets"], json_["animations"]});
  if (guiUndo_.size() > kHistoryLimit) guiUndo_.erase(guiUndo_.begin());
  guiRedo_.clear();
}

void ProjectDoc::restoreGui(const GuiSnap& s) {
  json_.set("uiPresets", s.uiPresets);
  if (s.animations.isNull()) json_.erase("animations");  // the project had none: keep the key absent
  else json_.set("animations", s.animations);
}

bool ProjectDoc::guiUndo() {
  if (guiUndo_.empty()) return false;
  guiRedo_.push_back({json_["uiPresets"], json_["animations"]});
  restoreGui(guiUndo_.back());
  guiUndo_.pop_back();
  lastKey_.clear();
  dirty_ = true;
  return true;
}

bool ProjectDoc::guiRedo() {
  if (guiRedo_.empty()) return false;
  guiUndo_.push_back({json_["uiPresets"], json_["animations"]});
  restoreGui(guiRedo_.back());
  guiRedo_.pop_back();
  lastKey_.clear();
  dirty_ = true;
  return true;
}

bool ProjectDoc::undo() {
  if (undo_.empty()) return false;
  redo_.push_back(snap());
  restore(undo_.back());
  undo_.pop_back();
  lastKey_.clear();
  dirty_ = true;
  return true;
}

bool ProjectDoc::redo() {
  if (redo_.empty()) return false;
  undo_.push_back(snap());
  restore(redo_.back());
  redo_.pop_back();
  lastKey_.clear();
  dirty_ = true;
  return true;
}

std::wstring ProjectDoc::assetPath(const std::string& rel) const {
  if (rel.empty() || rel.find('\0') != std::string::npos || rel.find(':') != std::string::npos) return L"";
  std::wstring w = Widen(rel);
  for (wchar_t& c : w)
    if (c == L'/') c = L'\\';
  if (w[0] == L'\\') return L"";
  // Reject any ".." path segment so crafted JSON cannot escape the project directory.
  size_t pos = 0;
  while (pos <= w.size()) {
    size_t slash = w.find(L'\\', pos);
    std::wstring seg = w.substr(pos, slash == std::wstring::npos ? std::wstring::npos : slash - pos);
    if (seg == L"..") return L"";
    if (slash == std::wstring::npos) break;
    pos = slash + 1;
  }
  return dir_ + L"\\" + w;
}
