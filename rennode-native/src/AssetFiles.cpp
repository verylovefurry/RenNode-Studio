#include "AssetFiles.h"

#include <commdlg.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>

#include "App.h"
#include "Js.h"
#include "Project.h"
#include "Utf.h"

namespace {
bool IsLetterOrDigit(wchar_t c) {
  WORD type = 0;
  if (!GetStringTypeW(CT_CTYPE1, &c, 1, &type)) return false;
  return (type & (C1_ALPHA | C1_DIGIT)) != 0;
}

std::wstring Nfc(const std::wstring& s) {
  if (s.empty()) return s;
  int n = NormalizeString(NormalizationC, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return s;
  std::wstring out(static_cast<size_t>(n), L'\0');
  n = NormalizeString(NormalizationC, s.c_str(), static_cast<int>(s.size()), out.data(), n);
  if (n <= 0) return s;
  out.resize(static_cast<size_t>(n));
  return out;
}

bool IsFile(const std::wstring& p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring Lower(std::wstring s) {
  CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
  return s;
}

std::wstring ToBackslash(std::wstring s) {
  for (wchar_t& c : s)
    if (c == L'/') c = L'\\';
  return s;
}

void StampNow(const std::wstring& path) {
  HANDLE h = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  SetFileTime(h, nullptr, &now, &now);
  CloseHandle(h);
}

// Splits "C:\a\b.png" into the name ("b.png").
std::wstring BaseName(const std::wstring& p) {
  size_t s = p.find_last_of(L"\\/");
  return s == std::wstring::npos ? p : p.substr(s + 1);
}
std::wstring ExtOf(const std::wstring& name) {
  size_t dot = name.find_last_of(L'.');
  return dot == std::wstring::npos || dot == 0 ? L"" : name.substr(dot);
}
}  // namespace

std::wstring SafeFileStem(const std::wstring& raw) {
  std::wstring s = Nfc(raw), out;
  for (wchar_t c : s) out += (c == L'_' || c == L'-' || IsLetterOrDigit(c)) ? c : L'_';
  std::wstring collapsed;
  for (wchar_t c : out)
    if (!(c == L'_' && !collapsed.empty() && collapsed.back() == L'_')) collapsed += c;
  size_t a = collapsed.find_first_not_of(L'_');
  if (a == std::wstring::npos) return L"";
  size_t b = collapsed.find_last_not_of(L'_');
  collapsed = collapsed.substr(a, b - a + 1);
  return collapsed.substr(0, 60);
}

std::wstring AssetFolder(const std::wstring& projectDir, const std::string& kind) {
  if (kind.empty()) return projectDir;
  std::wstring assets = projectDir + L"\\assets";
  CreateDirectoryW(assets.c_str(), nullptr);
  std::wstring dir = assets + L"\\" + Widen(kind);
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

void OpenInExplorer(const std::wstring& folder) {
  DWORD a = GetFileAttributesW(folder.c_str());
  if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY))
    ShellExecuteW(nullptr, L"explore", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool ImportAssetFile(const std::wstring& projectDir, const std::string& kind, const std::wstring& source, std::string& relOut, std::wstring& error) {
  if (!IsFile(source)) {
    error = tx("파일을 찾을 수 없습니다.");
    return false;
  }
  std::wstring orig = BaseName(source);
  std::wstring ext = Lower(ExtOf(orig));
  if (ext.empty()) ext = L".png";
  std::wstring stem = SafeFileStem(BaseNameNoExt(orig));
  if (stem.empty()) stem = L"asset";
  std::wstring dir = AssetFolder(projectDir, kind);
  std::wstring name = stem + L"_" + Widen(Base36Now()) + ext;
  std::wstring target = dir + L"\\" + name;
  for (int attempt = 0; attempt < 8 && GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES; ++attempt) {
    name = stem + L"_" + Widen(Base36Now() + RandomBase36(3)) + ext;
    target = dir + L"\\" + name;
  }
  if (!CopyFileW(source.c_str(), target.c_str(), FALSE)) {
    error = tx("파일을 복사하지 못했습니다.");
    return false;
  }
  // Windows keeps the source's modified time on copy; stamp "now" so the file sorts as newly added.
  StampNow(target);
  relOut = "assets/" + kind + "/" + Narrow(name);
  return true;
}

bool RenameAssetFile(const std::wstring& projectDir, const std::string& rel, const std::wstring& newName, std::string& relOut, std::wstring& error) {
  std::string clean = rel;
  std::replace(clean.begin(), clean.end(), '\\', '/');
  if (clean.rfind("assets/", 0) != 0 || clean.find("..") != std::string::npos) {
    error = tx("에셋 폴더의 파일만 이름을 바꿀 수 있습니다.");
    return false;
  }
  std::wstring src = projectDir + L"\\" + ToBackslash(Widen(clean));
  if (!IsFile(src)) {
    error = tx("파일을 찾을 수 없습니다.");
    return false;
  }
  std::wstring stem = SafeFileStem(newName);
  if (stem.empty()) {
    error = tx("파일 이름을 입력하세요.");
    return false;
  }
  std::wstring dir = src.substr(0, src.find_last_of(L'\\'));
  std::wstring ext = ExtOf(BaseName(src));
  std::wstring name = stem + ext;
  for (int n = 2; Exists(dir + L"\\" + name) && Lower(dir + L"\\" + name) != Lower(src); ++n) name = stem + L"_" + std::to_wstring(n) + ext;
  std::wstring target = dir + L"\\" + name;
  if (target != src && !MoveFileExW(src.c_str(), target.c_str(), 0)) {
    error = tx("파일 이름을 바꾸지 못했습니다.");
    return false;
  }
  relOut = clean.substr(0, clean.find_last_of('/') + 1) + Narrow(name);
  return true;
}

std::vector<std::wstring> PickFiles(HWND owner, const std::wstring& title, const std::wstring& filterName, const std::wstring& patterns, bool multiple) {
  std::vector<std::wstring> out;
  IFileOpenDialog* dlg = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return out;
  COMDLG_FILTERSPEC spec[] = {{filterName.c_str(), patterns.c_str()}};
  dlg->SetFileTypes(1, spec);
  dlg->SetTitle(title.c_str());
  FILEOPENDIALOGOPTIONS opts = 0;
  dlg->GetOptions(&opts);
  dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | (multiple ? FOS_ALLOWMULTISELECT : 0));
  if (SUCCEEDED(dlg->Show(owner))) {
    IShellItemArray* items = nullptr;
    if (SUCCEEDED(dlg->GetResults(&items))) {
      DWORD count = 0;
      items->GetCount(&count);
      for (DWORD i = 0; i < count; ++i) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(items->GetItemAt(i, &item))) {
          PWSTR path = nullptr;
          if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            out.push_back(path);
            CoTaskMemFree(path);
          }
          item->Release();
        }
      }
      items->Release();
    }
  }
  dlg->Release();
  return out;
}

std::wstring PickSaveFile(HWND owner, const std::wstring& title, const std::wstring& defaultName, const std::wstring& filterName, const std::wstring& pattern) {
  std::wstring out;
  IFileSaveDialog* dlg = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return out;
  COMDLG_FILTERSPEC spec{filterName.c_str(), pattern.c_str()};
  dlg->SetFileTypes(1, &spec);
  size_t dot = pattern.rfind(L'.');
  if (dot != std::wstring::npos) dlg->SetDefaultExtension(pattern.c_str() + dot + 1);
  dlg->SetFileName(defaultName.c_str());
  dlg->SetTitle(title.c_str());
  FILEOPENDIALOGOPTIONS opts = 0;
  dlg->GetOptions(&opts);
  dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT);
  IShellItem* item = nullptr;
  if (SUCCEEDED(dlg->Show(owner)) && SUCCEEDED(dlg->GetResult(&item))) {
    PWSTR path = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
      out = path;
      CoTaskMemFree(path);
    }
    item->Release();
  }
  dlg->Release();
  return out;
}

std::wstring PickFolder(HWND owner, const std::wstring& title) {
  std::wstring out;
  IFileOpenDialog* dlg = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return out;
  FILEOPENDIALOGOPTIONS opts = 0;
  dlg->GetOptions(&opts);
  dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
  dlg->SetTitle(title.c_str());
  IShellItem* item = nullptr;
  if (SUCCEEDED(dlg->Show(owner)) && SUCCEEDED(dlg->GetResult(&item))) {
    PWSTR path = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
      out = path;
      CoTaskMemFree(path);
    }
    item->Release();
  }
  dlg->Release();
  return out;
}

bool PickColor(HWND owner, const std::string& current, std::string& out) {
  static COLORREF custom[16] = {};
  unsigned r = 0x86, g = 0xef, b = 0xac;
  if (current.size() == 7 && current[0] == '#') sscanf_s(current.c_str() + 1, "%02x%02x%02x", &r, &g, &b);
  CHOOSECOLORW cc{sizeof cc};
  cc.hwndOwner = owner;
  cc.rgbResult = RGB(r, g, b);
  cc.lpCustColors = custom;
  cc.Flags = CC_RGBINIT | CC_FULLOPEN;
  if (!ChooseColorW(&cc)) return false;
  char buf[8];
  snprintf(buf, sizeof buf, "#%02x%02x%02x", GetRValue(cc.rgbResult), GetGValue(cc.rgbResult), GetBValue(cc.rgbResult));
  out = buf;  // lower-case, like <input type="color">
  return true;
}

bool HasNonEnglishName(const std::string& rel) {
  std::string name = rel.substr(rel.find_last_of('/') == std::string::npos ? 0 : rel.find_last_of('/') + 1);
  for (unsigned char c : name)
    if (c >= 0x80) return true;
  return false;
}

std::wstring FileStemOf(const std::string& rel) {
  std::wstring name = BaseName(Widen(rel));
  size_t dot = name.find_last_of(L'.');
  return dot != std::wstring::npos && dot > 0 ? name.substr(0, dot) : name;
}

std::wstring FileExtOf(const std::string& rel) { return ExtOf(BaseName(Widen(rel))); }

std::wstring BaseNameNoExt(const std::wstring& path) {
  std::wstring name = BaseName(path);
  size_t dot = name.find_last_of(L'.');
  return dot != std::wstring::npos && dot > 0 ? name.substr(0, dot) : name;
}

void ReplaceStringDeep(Json& j, const std::string& from, const std::string& to) {
  if (j.isString()) {
    if (j.asString() == from) j = Json::String(to);
  } else if (j.isArray()) {
    for (Json& x : j.items()) ReplaceStringDeep(x, from, to);
  } else if (j.isObject()) {
    for (auto& m : j.members()) ReplaceStringDeep(m.second, from, to);
  }
}

void PruneAnimations(Json& project) {
  Json* anims = project.find("animations");
  if (!anims || !anims->isObject() || anims->members().empty()) return;
  // Same test as the Electron store: is the source path written anywhere else in the project?
  Json copy = project;
  copy.set("animations", Json::Object());
  std::string rest = copy.Dump();
  auto& mem = anims->members();
  mem.erase(std::remove_if(mem.begin(), mem.end(), [&](const Json::Member& m) { return rest.find(Quote(m.first)) == std::string::npos; }), mem.end());
}
