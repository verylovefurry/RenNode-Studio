#include "SystemFonts.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

#include "App.h"
#include "Icons.h"
#include "Project.h"
#include "Theme.h"
#include "Utf.h"

namespace fs = std::filesystem;

namespace {

constexpr uint16_t kLangEnUs = 0x0409;
constexpr uint16_t kLangKoKr = 0x0412;

uint16_t ReadBE16(const uint8_t* p) { return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]); }
uint32_t ReadBE32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

bool ReadAt(std::ifstream& f, uint64_t offset, void* dst, size_t len) {
  f.clear();
  f.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
  if (!f) return false;
  f.read(reinterpret_cast<char*>(dst), static_cast<std::streamsize>(len));
  return f.gcount() == static_cast<std::streamsize>(len);
}

struct NameRec {
  uint16_t platformId = 0;
  uint16_t languageId = 0;
  uint16_t nameId = 0;
  std::string value;
};

std::string DecodeNameString(const std::vector<uint8_t>& raw, uint16_t platformId) {
  if (platformId == 0 || platformId == 3) {
    std::wstring ws;
    ws.reserve(raw.size() / 2);
    for (size_t i = 0; i + 1 < raw.size(); i += 2) {
      wchar_t c = static_cast<wchar_t>(ReadBE16(raw.data() + i));
      if (c != 0) ws.push_back(c);
    }
    return Narrow(ws);
  }
  std::string s;
  s.reserve(raw.size());
  for (uint8_t b : raw)
    if (b >= 32 && b < 127) s.push_back(static_cast<char>(b));
  return s;
}

std::vector<NameRec> ReadNameTable(std::ifstream& f, uint64_t fontOffset) {
  uint8_t header[12]{};
  if (!ReadAt(f, fontOffset, header, 12)) return {};
  uint16_t numTables = ReadBE16(header + 4);
  if (numTables == 0 || numTables > 256) return {};
  std::vector<uint8_t> dir(static_cast<size_t>(numTables) * 16);
  if (!ReadAt(f, fontOffset + 12, dir.data(), dir.size())) return {};

  uint32_t nameOffset = 0;
  bool found = false;
  for (uint16_t i = 0; i < numTables; ++i) {
    const uint8_t* e = dir.data() + static_cast<size_t>(i) * 16;
    if (std::memcmp(e, "name", 4) == 0) {
      nameOffset = ReadBE32(e + 8);
      found = true;
      break;
    }
  }
  if (!found) return {};

  uint8_t nh[6]{};
  if (!ReadAt(f, nameOffset, nh, 6)) return {};
  uint16_t count = ReadBE16(nh + 2);
  uint16_t stringOffset = ReadBE16(nh + 4);
  if (count == 0 || count > 2048) return {};
  std::vector<uint8_t> recs(static_cast<size_t>(count) * 12);
  if (!ReadAt(f, static_cast<uint64_t>(nameOffset) + 6, recs.data(), recs.size())) return {};

  std::vector<NameRec> out;
  for (uint16_t i = 0; i < count; ++i) {
    const uint8_t* b = recs.data() + static_cast<size_t>(i) * 12;
    uint16_t platformId = ReadBE16(b);
    uint16_t languageId = ReadBE16(b + 4);
    uint16_t nameId = ReadBE16(b + 6);
    if (nameId != 1 && nameId != 2 && nameId != 4 && nameId != 16 && nameId != 17) continue;
    uint16_t length = ReadBE16(b + 8);
    uint16_t offset = ReadBE16(b + 10);
    if (length == 0 || length > 1024) continue;
    std::vector<uint8_t> strBuf(length);
    if (!ReadAt(f, static_cast<uint64_t>(nameOffset) + stringOffset + offset, strBuf.data(), length)) continue;
    std::string val = DecodeNameString(strBuf, platformId);
    if (!val.empty()) out.push_back({platformId, languageId, nameId, std::move(val)});
  }
  return out;
}

std::string PickName(const std::vector<NameRec>& recs, std::initializer_list<uint16_t> ids, uint16_t lang) {
  for (uint16_t id : ids)
    for (const auto& r : recs)
      if (r.nameId == id && r.platformId == 3 && r.languageId == lang && !r.value.empty()) return r.value;
  return "";
}

std::string PickAnyName(const std::vector<NameRec>& recs, std::initializer_list<uint16_t> ids) {
  for (uint16_t id : ids) {
    for (const auto& r : recs)
      if (r.nameId == id && r.platformId == 3 && !r.value.empty()) return r.value;
    for (const auto& r : recs)
      if (r.nameId == id && !r.value.empty()) return r.value;
  }
  return "";
}

std::vector<SystemFontFace> ReadFontFaces(const std::wstring& filePath) {
  std::ifstream f(filePath, std::ios::binary);
  if (!f) return {};
  uint8_t tag[12]{};
  if (!ReadAt(f, 0, tag, 12)) return {};

  std::vector<uint32_t> offsets;
  if (std::memcmp(tag, "ttcf", 4) == 0) {
    uint32_t numFonts = ReadBE32(tag + 8);
    if (numFonts == 0 || numFonts > 64) return {};
    std::vector<uint8_t> tbl(static_cast<size_t>(numFonts) * 4);
    if (!ReadAt(f, 12, tbl.data(), tbl.size())) return {};
    for (uint32_t i = 0; i < numFonts; ++i) offsets.push_back(ReadBE32(tbl.data() + static_cast<size_t>(i) * 4));
  } else {
    offsets.push_back(0);
  }

  std::vector<SystemFontFace> out;
  std::string pathUtf8 = Narrow(filePath);
  for (size_t i = 0; i < offsets.size(); ++i) {
    auto recs = ReadNameTable(f, offsets[i]);
    std::string family = PickName(recs, {16, 1}, kLangEnUs);
    if (family.empty()) family = PickAnyName(recs, {16, 1});
    if (family.empty()) continue;
    std::string loc = PickName(recs, {16, 1}, kLangKoKr);
    if (loc.empty()) loc = family;
    std::string style = PickName(recs, {17, 2}, kLangEnUs);
    if (style.empty()) style = PickAnyName(recs, {17, 2});
    if (style.empty()) style = "Regular";

    SystemFontFace face;
    face.key = pathUtf8 + "#" + std::to_string(i);
    face.family = std::move(family);
    face.localizedFamily = std::move(loc);
    face.style = std::move(style);
    face.filePath = filePath;
    face.faceIndex = static_cast<int>(i);
    out.push_back(std::move(face));
  }
  return out;
}

bool HasFontExt(const std::wstring& name) {
  size_t dot = name.rfind(L'.');
  if (dot == std::wstring::npos) return false;
  std::wstring ext = name.substr(dot + 1);
  for (wchar_t& c : ext)
    if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
  return ext == L"ttf" || ext == L"otf" || ext == L"ttc" || ext == L"otc";
}

std::string LowerAscii(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return s;
}

std::wstring LowerWide(std::wstring s) {
  if (!s.empty()) CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
  return s;
}

std::string SafeFontFileName(const std::wstring& baseName) {
  std::string utf8 = Narrow(baseName);
  std::string out;
  for (char c : utf8) {
    if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.') out.push_back(c);
    else out.push_back('_');
  }
  if (out.empty()) out = "font.ttf";
  return out;
}

}  // namespace

const std::vector<SystemFontFace>& ListSystemFonts() {
  static std::vector<SystemFontFace> cache;
  static bool loaded = false;
  if (loaded) return cache;
  loaded = true;

  std::vector<std::wstring> dirs;
  wchar_t winDir[MAX_PATH]{};
  if (GetWindowsDirectoryW(winDir, MAX_PATH) > 0) dirs.push_back(std::wstring(winDir) + L"\\Fonts");
  wchar_t localApp[MAX_PATH]{};
  if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localApp)))
    dirs.push_back(std::wstring(localApp) + L"\\Microsoft\\Windows\\Fonts");

  std::set<std::wstring> seenFiles;
  std::map<std::string, SystemFontFace> unique;

  for (const std::wstring& dir : dirs) {
    std::error_code ec;
    if (!fs::exists(dir, ec)) continue;
    for (const auto& entry : fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
      if (ec) { ec.clear(); continue; }
      if (!entry.is_regular_file(ec)) continue;
      std::wstring p = entry.path().wstring();
      if (!HasFontExt(p)) continue;
      std::wstring low = LowerWide(p);
      if (!seenFiles.insert(low).second) continue;
      for (auto& face : ReadFontFaces(p)) {
        std::string uk = LowerAscii(face.family + " " + face.style);
        if (!unique.count(uk)) unique.emplace(std::move(uk), std::move(face));
      }
    }
  }

  cache.reserve(unique.size());
  for (auto& kv : unique) cache.push_back(std::move(kv.second));
  std::sort(cache.begin(), cache.end(), [](const SystemFontFace& a, const SystemFontFace& b) {
    std::wstring la = LowerWide(Widen(a.localizedFamily));
    std::wstring lb = LowerWide(Widen(b.localizedFamily));
    if (la != lb) return la < lb;
    return LowerAscii(a.style) < LowerAscii(b.style);
  });
  return cache;
}

bool AddSystemFontToProject(const std::wstring& projectDir,
                            Json& project,
                            const SystemFontFace& face,
                            std::string& outFontId,
                            std::wstring& error) {
  error.clear();
  Json* fonts = project.find("fonts");
  if (!fonts || !fonts->isArray()) fonts = &project.set("fonts", Json::Array());

  for (const Json& f : fonts->items()) {
    if (f["cssFamily"].str() == face.family && f["style"].str() == face.style &&
        static_cast<int>(f["faceIndex"].asNumber()) == face.faceIndex) {
      outFontId = f["id"].str();
      return true;
    }
  }

  std::wstring fontsDir = projectDir + L"\\assets\\fonts";
  SHCreateDirectoryExW(nullptr, fontsDir.c_str(), nullptr);

  std::wstring srcBase = fs::path(face.filePath).filename().wstring();
  std::string safeName = SafeFontFileName(srcBase);
  std::wstring dstAbs = fontsDir + L"\\" + Widen(safeName);
  if (GetFileAttributesW(dstAbs.c_str()) == INVALID_FILE_ATTRIBUTES) {
    if (!CopyFileW(face.filePath.c_str(), dstAbs.c_str(), FALSE)) {
      error = tx("폰트 파일을 프로젝트로 복사하지 못했습니다.");
      return false;
    }
  }

  std::string id = "font_" + Base36Now() + RandomBase36(3);
  std::string displayName = face.localizedFamily;
  if (!face.style.empty() && LowerAscii(face.style) != "regular") displayName += " " + face.style;

  Json asset = Json::Object();
  asset.set("id", Json::String(id));
  asset.set("name", Json::String(displayName));
  asset.set("filePath", Json::String("assets/fonts/" + safeName));
  asset.set("faceIndex", Json::Number(face.faceIndex));
  asset.set("cssFamily", Json::String(face.family));
  asset.set("style", Json::String(face.style));
  fonts->push(std::move(asset));
  outFontId = id;
  return true;
}

// ---------------------------------------------------------------------------------------------------
// FontPickerDialog

void FontPickerDialog::open(const std::wstring& title, std::function<void(const SystemFontFace&)> onPicked) {
  title_ = title.empty() ? tx("설치된 시스템 폰트 선택") : title;
  query_.clear();
  onPicked_ = std::move(onPicked);
  listScroll_ = 0.0f;
  ModalDialog::show();
}

bool FontPickerDialog::key(UINT vk) {
  if (vk == VK_ESCAPE) {
    close();
    return true;
  }
  return ModalDialog::key(vk);
}

bool FontPickerDialog::wheel(float x, float y, float delta) {
  if (listRect_.contains(x, y)) {
    listScroll_ = std::max(0.0f, listScroll_ - delta * 0.8f);
    return true;
  }
  return ModalDialog::wheel(x, y, delta);
}

void FontPickerDialog::paintBody() {
  Gfx& g = *h_.gfx;
  RectF searchBox = take(34);
  y_ += 10;
  textInput(prefix_ + "search", searchBox, query_, [this](const std::wstring& s) {
    query_ = s;
    listScroll_ = 0.0f;
  }, false, nullptr, tx("폰트 이름 검색..."));

  const auto& allFaces = ListSystemFonts();
  std::wstring lq = LowerWide(query_);
  std::vector<const SystemFontFace*> filtered;
  filtered.reserve(allFaces.size());
  for (const auto& f : allFaces) {
    if (lq.empty()) {
      filtered.push_back(&f);
      continue;
    }
    std::wstring hay = LowerWide(Widen(f.family + " " + f.localizedFamily + " " + f.style));
    if (hay.find(lq) != std::wstring::npos) filtered.push_back(&f);
  }

  RectF countRow = take(20);
  y_ += 6;
  g.text(tx("설치된 폰트") + L" (" + std::to_wstring(filtered.size()) + L")", countRow, {12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::muted);

  // Virtualized font list
  listRect_ = take(340);
  y_ += 10;
  const float rowH = 40.0f;
  listH_ = static_cast<float>(filtered.size()) * rowH;
  listScroll_ = std::clamp(listScroll_, 0.0f, std::max(0.0f, listH_ - listRect_.h));

  g.fillRound(listRect_, 8, theme::paper);
  g.strokeRound(listRect_, 8, theme::rule);
  RectF savedClip = clip_;
  clip_ = listRect_;
  g.pushClip(listRect_);

  size_t first = static_cast<size_t>(std::max(0.0f, std::floor(listScroll_ / rowH)));
  size_t last = std::min(filtered.size(), first + static_cast<size_t>(std::ceil(listRect_.h / rowH)) + 2);
  for (size_t i = first; i < last; ++i) {
    const SystemFontFace& f = *filtered[i];
    RectF r{listRect_.x + 4, listRect_.y + i * rowH - listScroll_, listRect_.w - 14, rowH};
    bool hv = r.contains(mouseX_, mouseY_) && listRect_.contains(mouseX_, mouseY_);
    if (hv) g.fillRound({r.x, r.y + 2, r.w, r.h - 4}, 6, theme::paper3);

    std::wstring styleW = Widen(f.style);
    float sw = g.measure(styleW, {11.5f}) + 8;
    g.text(styleW, {r.right() - sw - 6, r.y, sw, r.h}, {11.5f}, theme::muted, TextAlign::Trailing);

    // Live typeface preview using DirectWrite system family
    RichText rt;
    rt.font.family = Widen(f.family);
    rt.size = 14.5f;
    std::wstring sample = Widen(f.localizedFamily) + L"  " + tx("가나다 Aa");
    D2D1_SIZE_F sz = g.richSize(sample, rt);
    RectF sampleClip{r.x + 10, r.y, std::max(40.0f, r.w - sw - 22), r.h};
    g.pushClip(sampleClip);
    g.richText(sample, sampleClip.x, r.y + (r.h - sz.height) / 2, rt, theme::ink);
    g.popClip();

    SystemFontFace picked = f;
    addHit(r, [this, picked] {
      auto cb = onPicked_;
      close();
      if (cb) cb(picked);
    });
  }
  g.popClip();
  clip_ = savedClip;

  if (listH_ > listRect_.h) {
    float th = std::max(28.0f, listRect_.h * listRect_.h / listH_);
    float ty = listRect_.y + (listRect_.h - th) * (listScroll_ / (listH_ - listRect_.h));
    g.fillRound({listRect_.right() - 6, ty + 2, 4, th - 4}, 2, theme::ruleStrong);
  }

  // Footer license notice
  std::wstring notice = tx("선택한 폰트 파일은 게임에 함께 포함됩니다. 배포 전에 폰트 라이선스를 확인하세요.");
  int lines = std::max(1, g.countLines(notice, col_.w, {12.0f}, 18));
  g.textBlock(notice, take(lines * 18.0f), {12.0f}, theme::faint, 18, lines);
}
