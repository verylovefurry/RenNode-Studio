#include "GuiPresetZip.h"

#include <windows.h>
#include <shlobj.h>

#include <cctype>
#include <fstream>
#include <functional>
#include <map>

#include "AnimatedImages.h"
#include "App.h"
#include "Project.h"
#include "ProjectDefaults.h"
#include "Utf.h"
#include "Zip.h"

namespace {
// /\.(png|jpe?g|webp|gif|avif|bmp|svg)$/i
bool IsImagePath(const std::string& s) {
  size_t dot = s.rfind('.');
  if (dot == std::string::npos) return false;
  std::string ext;
  for (size_t i = dot + 1; i < s.size(); ++i) ext += static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
  for (const char* e : {"png", "jpg", "jpeg", "webp", "gif", "avif", "bmp", "svg"})
    if (ext == e) return true;
  return false;
}

// Every string that looks like an image path goes through fn (keys untouched, order kept).
void MapImagePaths(Json& j, const std::function<std::string(const std::string&)>& fn) {
  switch (j.type()) {
    case Json::Type::String:
      if (IsImagePath(j.asString())) j = Json::String(fn(j.asString()));
      break;
    case Json::Type::Array:
      for (Json& v : j.items()) MapImagePaths(v, fn);
      break;
    case Json::Type::Object:
      for (auto& m : j.members()) MapImagePaths(m.second, fn);
      break;
    default: break;
  }
}

std::wstring Native(const std::string& rel) {
  std::wstring w = Widen(rel);
  for (wchar_t& c : w)
    if (c == L'/') c = L'\\';
  return w;
}

std::string ExtOf(const std::string& rel) {
  size_t slash = rel.find_last_of("/\\");
  size_t dot = rel.rfind('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash) || dot + 1 == rel.size()) return "";
  return rel.substr(dot);
}
bool IsSafeRelPath(const std::string& rel) {
  if (rel.empty() || rel.find('\0') != std::string::npos || rel.find(':') != std::string::npos) return false;
  if (rel[0] == '/' || rel[0] == '\\') return false;
  size_t pos = 0;
  while (pos <= rel.size()) {
    size_t slash = rel.find_first_of("/\\", pos);
    std::string seg = rel.substr(pos, slash == std::string::npos ? std::string::npos : slash - pos);
    if (seg == "..") return false;
    if (slash == std::string::npos) break;
    pos = slash + 1;
  }
  return true;
}

bool ReadBinaryFile(const std::wstring& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamsize sz = f.tellg();
  if (sz < 0 || sz > 256 * 1024 * 1024) return false;
  out.resize(static_cast<size_t>(sz));
  f.seekg(0);
  return sz == 0 || f.read(reinterpret_cast<char*>(out.data()), sz).good();
}

bool WriteBinaryFile(const std::wstring& path, const std::vector<uint8_t>& data) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  if (!data.empty()) f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return f.good();
}
}  // namespace

bool ExportGuiPresetZip(const std::wstring& projectDir, const Json& preset, const std::wstring& dest, std::wstring& error) {
  ZipWriter zip;
  std::map<std::string, std::string> packed;
  int n = 0;
  Json portable = preset;
  MapImagePaths(portable, [&](const std::string& rel) {
    auto it = packed.find(rel);
    if (it != packed.end()) return it->second;
    if (!IsSafeRelPath(rel)) return std::string();
    std::vector<uint8_t> bytes;
    if (!ReadBinaryFile(projectDir + L"\\" + Native(rel), bytes)) return rel;
    std::string ext = ExtOf(rel);
    std::string zipRel = "images/img_" + std::to_string(++n) + (ext.empty() ? ".png" : ext);
    zip.add(zipRel, bytes);
    packed[rel] = zipRel;
    return zipRel;
  });
  Json root = Json::Object();
  root.set("format", Json::String("rennode-gui-pack-v4"));
  root.set("exportedAt", Json::String(NowIso()));
  root.set("preset", portable);
  zip.add("preset.json", root.Dump(2));
  zip.add("README.txt", Narrow(tx("RenNode Studio Ren'Py GUI Pack: {0}\nAuthor: {1}\nVersion: {2}\n\n[GUI 프리셋] 탭에서 'ZIP 가져오기'로 적용할 수 있습니다.\n",
                                    {Widen(preset["name"].str()), Widen(preset["author"].str()), Widen(preset["version"].str())})));
  if (!zip.save(dest)) {
    error = tx("파일을 저장하지 못했습니다: {0}", {dest});
    return false;
  }
  return true;
}

bool ImportGuiPresetZip(Json& project, const std::wstring& projectDir, const std::wstring& source, Json& added, std::wstring& error) {
  ZipReader zip;
  if (!zip.open(source)) {
    error = tx("ZIP 분석 실패: {0}", {tx("ZIP 파일을 읽을 수 없습니다.")});
    return false;
  }
  auto entryOf = [&](const std::string& name) -> const ZipReader::Entry* {
    for (const auto& e : zip.entries())
      if (e.name == name) return &e;
    return nullptr;
  };
  const ZipReader::Entry* pj = entryOf("preset.json");
  if (!pj) {
    error = tx("유효한 GUI 프리셋 ZIP이 아닙니다 (preset.json 누락).");
    return false;
  }
  std::vector<uint8_t> raw;
  Json parsed;
  if (!zip.read(*pj, raw) || !Json::Parse(std::string_view(reinterpret_cast<const char*>(raw.data()), raw.size()), parsed)) {
    error = tx("ZIP 분석 실패: {0}", {L"preset.json"});
    return false;
  }
  Json rawPreset = parsed["preset"].isNull() || (parsed["preset"].type() == Json::Type::Bool && !parsed["preset"].asBool()) ? parsed : parsed["preset"];
  if (!rawPreset.isObject()) {
    error = tx("유효한 GUI 프리셋 ZIP이 아닙니다 (preset.json 누락).");
    return false;
  }
  std::string newId = "preset_imp_" + Base36Now();
  std::string packFolder = "assets/gui/packs/" + newId;
  std::wstring absPackDir = projectDir + L"\\" + Native(packFolder);
  SHCreateDirectoryExW(nullptr, absPackDir.c_str(), nullptr);
  // Only plain image entries inside images/ are extracted, by base name, so a crafted ZIP cannot write elsewhere.
  MapImagePaths(rawPreset, [&](const std::string& val) -> std::string {
    const ZipReader::Entry* e = entryOf(val);
    if (!e || e->isDir || e->name.rfind("images/", 0) != 0 || e->name.find('/', 7) != std::string::npos || e->name.size() == 7) return "";
    std::string base = e->name.substr(7);
    size_t bs = base.find_last_of('\\');
    if (bs != std::string::npos) base = base.substr(bs + 1);
    std::string fname;
    for (char c : base) fname += std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-' ? c : '_';
    if (fname.empty() || fname == "." || fname == "..") return "";
    std::vector<uint8_t> bytes;
    if (!zip.read(*e, bytes)) return "";
    WriteBinaryFile(absPackDir + L"\\" + Widen(fname), bytes);
    std::string rel = packFolder + "/" + fname;
    if (MayBeAnimatedImage(rel)) {
      std::wstring animErr;
      RegisterProjectAnimation(projectDir, project, rel, animErr);
    }
    return rel;
  });
  // { ...createDefaultGuiPreset(), ...restored, id, isBuiltinBase: false }, normalized like a loaded project.
  Json merged = CreateDefaultGuiPreset();
  for (const auto& m : rawPreset.members()) merged.set(m.first, m.second);
  merged.set("id", Json::String(newId));
  merged.set("isBuiltinBase", Json::Bool(false));
  Json probe = project;
  Json one = Json::Array();
  one.push(merged);
  probe.set("uiPresets", one);
  NormalizeProject(probe);
  added = probe["uiPresets"].size() ? probe["uiPresets"][0] : merged;
  Json* list = project.find("uiPresets");
  if (!list || !list->isArray()) list = &project.set("uiPresets", Json::Array());
  list->push(added);
  return true;
}
