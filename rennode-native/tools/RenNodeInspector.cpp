// RenNode Forensic Inspector — Standalone Watermark & Attribution Analyzer
// Inspects single game files (.rpy, .rpym, .rpyc, .rpymc, .png, .rpa) or entire exported/built
// Ren'Py game folders to verify RenNode Studio Free Edition cryptographic signatures and detect
// visible watermark tampering/removal.
//
// CLI usage:  RenNodeInspector.exe --cli <file-or-folder>
// GUI usage:  RenNodeInspector.exe [initial-file-or-folder]

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "../src/Gfx.h"
#include "../src/Icons.h"
#include "../src/Theme.h"
#include "../src/Utf.h"
#include "../src/Watermark.h"

namespace fs = std::filesystem;

namespace {

constexpr UINT WM_SCAN_DONE = WM_APP + 10;

bool CopyTextToClipboard(HWND hwnd, const std::wstring& text) {
  if (!OpenClipboard(hwnd)) return false;
  EmptyClipboard();
  size_t bytes = (text.size() + 1) * sizeof(wchar_t);
  HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (hg) {
    void* dst = GlobalLock(hg);
    if (dst) {
      std::memcpy(dst, text.c_str(), bytes);
      GlobalUnlock(hg);
    }
    SetClipboardData(CF_UNICODETEXT, hg);
  }
  CloseClipboard();
  return hg != nullptr;
}

uint32_t LayerColor(const std::string& layer) {
  if (layer == "visible") return theme::accent2;
  if (layer == "ast") return theme::accent;
  if (layer == "stego") return theme::sky;
  if (layer == "png") return theme::accentHi;
  if (layer == "rpyc") return theme::accent2;
  if (layer == "rpa") return theme::rose;
  return theme::ink2;
}

std::wstring LayerLabel(const std::string& layer) {
  if (layer == "visible") return L"VISIBLE";
  if (layer == "ast") return L"AST";
  if (layer == "stego") return L"STEGO";
  if (layer == "png") return L"PNG";
  if (layer == "rpyc") return L"RPYC";
  if (layer == "rpa") return L"RPA";
  return Widen(layer);
}

class InspectorWindow {
 public:
  explicit InspectorWindow(std::wstring initialPath) : initialPath_(std::move(initialPath)) {}
  ~InspectorWindow() {
    if (worker_.joinable()) worker_.join();
  }

  bool create(HINSTANCE inst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"RenNodeForensicInspector";
    RegisterClassExW(&wc);

    HDC scr = GetDC(nullptr);
    int sysDpi = scr ? GetDeviceCaps(scr, LOGPIXELSX) : 96;
    if (scr) ReleaseDC(nullptr, scr);
    if (sysDpi <= 0) sysDpi = 96;

    int pxW = MulDiv(780, sysDpi, 96);
    int pxH = MulDiv(600, sysDpi, 96);
    int x = (GetSystemMetrics(SM_CXSCREEN) - pxW) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - pxH) / 2;

    DWORD style = WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN;
    hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"RenNode Forensic Inspector", style, x, y, pxW, pxH, nullptr, nullptr, inst, this);
    if (!hwnd_) return false;

    DWORD pref = 2;  // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33, &pref, sizeof(pref));
    MARGINS m{0, 0, 0, 1};
    DwmExtendFrameIntoClientArea(hwnd_, &m);
    DragAcceptFiles(hwnd_, TRUE);

    if (!gfx_.init(hwnd_)) return false;
    gfx_.setDpi(static_cast<float>(GetDpiForWindow(hwnd_)));

    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);

    if (!initialPath_.empty()) startScan(initialPath_);
    return true;
  }

 private:
  struct Hit {
    std::string id;
    RectF rect;
    std::function<void()> act;
    bool enabled = true;
  };

  float px2dip(int v) const { return v * 96.0f / gfx_.dpi(); }
  void invalidate() {
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
  }

  void addHit(const std::string& id, const RectF& r, std::function<void()> act, bool enabled = true) {
    hits_.push_back({id, r, std::move(act), enabled});
  }

  const Hit* hitAt(float x, float y) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
      if (it->rect.contains(x, y)) return &*it;
    return nullptr;
  }

  void pickTarget(bool folder) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) || !dlg) return;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : 0));
    dlg->SetTitle(folder ? L"분석할 게임 폴더 선택" : L"분석할 파일 선택 (.rpy, .rpyc, .png, .rpa)");
    if (!folder) {
      COMDLG_FILTERSPEC specs[] = {
          {L"Ren'Py 분석 대상 (*.rpy;*.rpym;*.rpyc;*.png;*.rpa)", L"*.rpy;*.rpym;*.rpyc;*.rpymc;*.png;*.rpa"},
          {L"모든 파일 (*.*)", L"*.*"},
      };
      dlg->SetFileTypes(2, specs);
    }
    if (SUCCEEDED(dlg->Show(hwnd_))) {
      IShellItem* item = nullptr;
      if (SUCCEEDED(dlg->GetResult(&item)) && item) {
        PWSTR p = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
          std::wstring chosen = p;
          CoTaskMemFree(p);
          startScan(chosen);
        }
        item->Release();
      }
    }
    dlg->Release();
  }

  void startScan(const std::wstring& path) {
    if (scanning_) return;
    scanning_ = true;
    hasReport_ = false;
    scroll_ = 0.0f;
    toast_.clear();
    scanningPath_ = path;
    invalidate();

    HWND target = hwnd_;
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([path, target] {
      auto* rep = new WatermarkReport(InspectWatermarkPath(path));
      PostMessageW(target, WM_SCAN_DONE, 0, reinterpret_cast<LPARAM>(rep));
    });
  }

  void drawBtn(const std::string& id, const RectF& r, const wchar_t* label, Glyph glyph, bool primary, bool enabled,
               std::function<void()> act) {
    Gfx& g = gfx_;
    bool hv = enabled && r.contains(mouseX_, mouseY_);
    bool pr = enabled && pressedId_ == id && hv;
    RectF dr = pr ? RectF{r.x, r.y + 1.0f, r.w, r.h} : r;
    float rad = primary ? (dr.h * 0.5f) : theme::radiusInner;

    uint32_t bg = primary ? (hv ? theme::accentHi : theme::accent) : (hv ? theme::paper4 : theme::paper3);
    uint32_t fg = primary ? theme::accentInk : (hv ? theme::ink : theme::ink2);
    if (!enabled) g.pushOpacity(0.45f);
    g.fillRound(dr, rad, bg);
    if (!primary) g.strokeRound({dr.x + 0.5f, dr.y + 0.5f, dr.w - 1.0f, dr.h - 1.0f}, rad, hv ? theme::ruleStrong : theme::rule);
    TextStyle st{13.0f, primary ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM};
    float tw = g.measure(label, st);
    float x0 = dr.x + (dr.w - tw - 20.0f) * 0.5f;
    DrawGlyph(g, glyph, x0 + 7.0f, dr.y + dr.h * 0.5f, 13.5f, fg);
    g.text(label, {x0 + 20.0f, dr.y, tw + 2.0f, dr.h}, st, fg);
    if (!enabled) g.popOpacity();
    if (enabled) addHit(id, r, std::move(act));
  }

  void paint() {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    width_ = px2dip(rc.right - rc.left);
    height_ = px2dip(rc.bottom - rc.top);

    if (!gfx_.beginDraw()) return;
    Gfx& g = gfx_;
    hits_.clear();
    g.clear(theme::paper);

    // ---- Frameless Dark Header (47 DIPs)
    const float hh = theme::headerHeight;
    g.fillRect({0, 0, width_, hh}, theme::paper2);
    g.line(0, hh - 0.5f, width_, hh - 0.5f, theme::rule);

    RectF mark{14.0f, (hh - 26.0f) * 0.5f, 26.0f, 26.0f};
    g.fillRound(mark, 7.0f, theme::accent);
    g.text(L"R", mark, {14.0f, DWRITE_FONT_WEIGHT_BOLD}, theme::accentInk, TextAlign::Center);
    g.text(L"RenNode Forensic Inspector", {48.0f, 7.0f, 260.0f, 18.0f}, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(L"무료 버전 워터마크·포렌식 분석 툴", {48.0f, 24.0f, 260.0f, 16.0f}, {11.5f}, theme::muted);

    const float cw = theme::captionButtonWidth;
    capClose_ = {width_ - cw, 0, cw, hh};
    capMin_ = {width_ - cw * 2.0f, 0, cw, hh};
    if (capMin_.contains(mouseX_, mouseY_)) g.fillRect(capMin_, theme::paper3);
    g.line(capMin_.x + cw * 0.5f - 5.0f, hh * 0.5f, capMin_.x + cw * 0.5f + 5.0f, hh * 0.5f, theme::ink2);
    addHit("cap:min", capMin_, [this] { ShowWindow(hwnd_, SW_MINIMIZE); });

    bool clsHv = capClose_.contains(mouseX_, mouseY_);
    if (clsHv) g.fillRect(capClose_, theme::closeHover);
    float cx = capClose_.x + cw * 0.5f, cy = hh * 0.5f;
    g.line(cx - 5.0f, cy - 5.0f, cx + 5.0f, cy + 5.0f, clsHv ? 0xFFFFFFFF : theme::ink2);
    g.line(cx + 5.0f, cy - 5.0f, cx - 5.0f, cy + 5.0f, clsHv ? 0xFFFFFFFF : theme::ink2);
    addHit("cap:close", capClose_, [this] { DestroyWindow(hwnd_); });

    // ---- Top Toolbar
    const float pad = 24.0f;
    const float cwArea = width_ - pad * 2.0f;
    float y = hh + 18.0f;
    drawBtn("act:folder", {pad, y, 138.0f, 34.0f}, L"폴더 전체 분석", Glyph::FolderOpen, true, !scanning_, [this] { pickTarget(true); });
    drawBtn("act:file", {pad + 148.0f, y, 118.0f, 34.0f}, L"개별 파일 분석", Glyph::File, false, !scanning_, [this] { pickTarget(false); });
    drawBtn("act:copy", {width_ - pad - 118.0f, y, 118.0f, 34.0f}, L"리포트 복사", Glyph::Copy, false, hasReport_ && !scanning_, [this] {
      CopyTextToClipboard(hwnd_, FormatWatermarkReportText(report_, true));
      toast_ = L"포렌식 리포트를 클립보드에 복사했습니다.";
      SetTimer(hwnd_, 1, 2200, nullptr);
    });
    y += 48.0f;

    // ---- Body
    if (scanning_) {
      RectF box{pad, y, cwArea, height_ - y - 24.0f};
      g.fillRound(box, theme::radiusCard, theme::paper2);
      g.strokeRound(box, theme::radiusCard, theme::rule);
      DrawGlyph(g, Glyph::Search, box.x + box.w * 0.5f, box.y + box.h * 0.5f - 24.0f, 28.0f, theme::accent);
      g.text(L"파일 및 아카이브(.rpy / .rpyc / .png / .rpa)를 정밀 분석하는 중...",
             {box.x + 20.0f, box.y + box.h * 0.5f + 8.0f, box.w - 40.0f, 24.0f}, {14.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink, TextAlign::Center);
      g.text(scanningPath_, {box.x + 24.0f, box.y + box.h * 0.5f + 34.0f, box.w - 48.0f, 20.0f},
             {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted, TextAlign::Center);
    } else if (!hasReport_) {
      RectF drop{pad, y, cwArea, height_ - y - 24.0f};
      g.fillRound(drop, theme::radiusCard, theme::paper2);
      g.strokeRound({drop.x + 0.5f, drop.y + 0.5f, drop.w - 1.0f, drop.h - 1.0f}, theme::radiusCard, theme::ruleStrong, 1.0f, true);
      DrawGlyph(g, Glyph::Shield, drop.x + drop.w * 0.5f, drop.y + drop.h * 0.5f - 36.0f, 36.0f, theme::accent);
      g.text(L"게임 폴더 또는 개별 파일을 여기에 끌어다 놓으세요",
             {drop.x + 24.0f, drop.y + drop.h * 0.5f + 2.0f, drop.w - 48.0f, 26.0f}, {15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink, TextAlign::Center);
      g.text(L"지원 형식: .rpy / .rpym (스크립트·스테가노그래피), .rpyc (컴파일 바이트코드), .png (메타 청크), .rpa (패키지 아카이브)",
             {drop.x + 32.0f, drop.y + drop.h * 0.5f + 34.0f, drop.w - 64.0f, 22.0f}, {12.5f}, theme::muted, TextAlign::Center);
    } else {
      // 1. Verdict Banner
      uint32_t vBg = theme::paper2, vBrd = theme::rule, vTone = theme::muted;
      Glyph vGlyph = Glyph::Shield;
      std::wstring vTitle, vSub;
      if (report_.verifiedFreeEdition && report_.tamperSuspected) {
        vBg = theme::roseSoft;
        vBrd = theme::rose;
        vTone = theme::rose;
        vGlyph = Glyph::Warning;
        vTitle = L"무료 버전 제작 확인 — 워터마크 삭제/변조 감지됨";
        vSub = L"가시 워터마크가 제거되었거나 일부 훼손되었으나, SHA-256 포렌식 서명이 무료 버전 제작임을 증명합니다.";
      } else if (report_.verifiedFreeEdition) {
        vBg = theme::accentSoft;
        vBrd = theme::accent;
        vTone = theme::accent;
        vGlyph = Glyph::CheckCircle;
        vTitle = L"무료 버전 제작 확인 — 워터마크 정상";
        vSub = L"SHA-256 암호화 포렌식 토큰 검증을 통과했으며, 무료 버전 워터마크가 확인되었습니다.";
      } else if (report_.visibleHookCount > 0) {
        vBg = theme::accent2Soft;
        vBrd = theme::accent2;
        vTone = theme::accent2;
        vGlyph = Glyph::Warning;
        vTitle = L"RenNode 워터마크 흔적 감지 (토큰 미검출)";
        vSub = L"워터마크 훅 일부가 존재하나 암호화 서명 토큰은 발견되지 않았습니다.";
      } else {
        vTitle = L"RenNode Studio 무료 버전 서명이 검출되지 않았습니다";
        vSub = L"검사한 파일에서 유효한 RNF1 암호화 서명이나 워터마크 흔적이 발견되지 않았습니다.";
      }
      RectF banner{pad, y, cwArea, 68.0f};
      g.fillRound(banner, theme::radiusCard, vBg);
      g.strokeRound({banner.x + 0.5f, banner.y + 0.5f, banner.w - 1.0f, banner.h - 1.0f}, theme::radiusCard, vBrd);
      DrawGlyph(g, vGlyph, banner.x + 28.0f, banner.y + 34.0f, 22.0f, vTone);
      g.text(vTitle, {banner.x + 52.0f, banner.y + 12.0f, banner.w - 68.0f, 24.0f}, {15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
      g.text(vSub, {banner.x + 52.0f, banner.y + 37.0f, banner.w - 68.0f, 20.0f}, {12.5f}, theme::ink2);
      y = banner.bottom() + 12.0f;

      // 2. Cryptographic Metadata & Layer Counters
      RectF meta{pad, y, cwArea, 92.0f};
      g.fillRound(meta, theme::radiusCard, theme::paper2);
      g.strokeRound({meta.x + 0.5f, meta.y + 0.5f, meta.w - 1.0f, meta.h - 1.0f}, theme::radiusCard, theme::rule);

      wchar_t hashBuf[32] = L"-";
      std::wstring editionStr = L"-";
      std::wstring utcStr = L"-";
      if (report_.verifiedFreeEdition) {
        swprintf_s(hashBuf, L"%08X", report_.primaryToken.projectHash);
        editionStr = L"Free (RNF1 v1 · SHA-256)";
        utcStr = FormatUtcTimestamp(report_.primaryToken.exportUtc);
      }
      float colW = (meta.w - 32.0f) / 4.0f;
      auto kv = [&](int idx, const wchar_t* k, const std::wstring& v, bool mono) {
        float kx = meta.x + 16.0f + idx * colW;
        g.text(k, {kx, meta.y + 10.0f, colW - 8.0f, 16.0f}, {11.5f}, theme::muted);
        g.text(v, {kx, meta.y + 27.0f, colW - 8.0f, 20.0f}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, mono}, theme::ink);
      };
      kv(0, L"에디션 검증", editionStr, false);
      kv(1, L"프로젝트 지문", hashBuf, true);
      kv(2, L"내보내기 시각", utcStr, true);
      kv(3, L"검사 파일 수", std::to_wstring(report_.filesScanned) + L"개", false);

      g.line(meta.x + 16.0f, meta.y + 54.0f, meta.right() - 16.0f, meta.y + 54.0f, theme::rule);

      // Layer badges row
      struct Chip { const wchar_t* name; std::wstring val; uint32_t col; };
      Chip chips[] = {
          {L"가시 훅", std::to_wstring(report_.visibleHookCount) + L"/4", report_.visibleWatermarkIntact ? theme::accent : theme::rose},
          {L"AST", std::to_wstring(report_.countAst), report_.countAst ? theme::accent : theme::muted},
          {L"스테가노", std::to_wstring(report_.countStego), report_.countStego ? theme::sky : theme::muted},
          {L"RPYC", std::to_wstring(report_.countRpyc), report_.countRpyc ? theme::accent2 : theme::muted},
          {L"PNG", std::to_wstring(report_.countPng), report_.countPng ? theme::accentHi : theme::muted},
          {L"RPA", std::to_wstring(report_.countRpa), report_.countRpa ? theme::rose : theme::muted},
      };
      float cx0 = meta.x + 16.0f;
      for (const auto& ch : chips) {
        std::wstring s = std::wstring(ch.name) + L" " + ch.val;
        float w = g.measure(s, {11.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 18.0f;
        RectF cr{cx0, meta.y + 62.0f, w, 22.0f};
        g.fillRound(cr, 5.0f, theme::paper3);
        g.text(s, cr, {11.5f, DWRITE_FONT_WEIGHT_MEDIUM}, ch.col, TextAlign::Center);
        cx0 += w + 8.0f;
      }
      y = meta.bottom() + 12.0f;

      // 3. Scrollable Evidence List
      listRect_ = {pad, y, cwArea, height_ - y - 20.0f};
      g.fillRound(listRect_, theme::radiusCard, theme::paper2);
      g.strokeRound({listRect_.x + 0.5f, listRect_.y + 0.5f, listRect_.w - 1.0f, listRect_.h - 1.0f}, theme::radiusCard, theme::rule);

      RectF hdr{listRect_.x, listRect_.y, listRect_.w, 32.0f};
      g.text(L"검출 증거 목록 (" + std::to_wstring(report_.findings.size()) + L"건)",
             {hdr.x + 14.0f, hdr.y, 260.0f, hdr.h}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink2);
      g.text(report_.targetPath, {hdr.x + 240.0f, hdr.y, hdr.w - 256.0f, hdr.h},
             {11.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted, TextAlign::Trailing);
      g.line(hdr.x, hdr.bottom(), hdr.right(), hdr.bottom(), theme::rule);

      RectF body{listRect_.x + 1.0f, hdr.bottom() + 1.0f, listRect_.w - 2.0f, listRect_.h - hdr.h - 2.0f};
      const float rowH = 30.0f;
      contentH_ = static_cast<float>(report_.findings.size()) * rowH + 8.0f;
      scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, contentH_ - body.h));

      g.pushClip(body);
      if (report_.findings.empty()) {
        g.text(L"검출된 포렌식 증거가 없습니다.", body, {13.0f}, theme::muted, TextAlign::Center);
      } else {
        float ry = body.y + 4.0f - scroll_;
        for (size_t i = 0; i < report_.findings.size(); ++i) {
          RectF row{body.x + 8.0f, ry, body.w - 20.0f, rowH};
          ry += rowH;
          if (row.bottom() < body.y || row.y > body.bottom()) continue;
          const auto& f = report_.findings[i];
          if (i % 2 == 1) g.fillRound(row, 4.0f, 0x12FFFFFF);
          RectF tag{row.x + 6.0f, row.y + 5.0f, 62.0f, 20.0f};
          g.fillRound(tag, 4.0f, theme::paper3);
          g.text(LayerLabel(f.layer), tag, {10.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true}, LayerColor(f.layer), TextAlign::Center);
          float pathW = std::min(280.0f, row.w * 0.42f);
          g.text(f.filePath, {tag.right() + 10.0f, row.y, pathW, row.h}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink);
          g.text(Widen(f.detail), {tag.right() + 18.0f + pathW, row.y, row.right() - (tag.right() + 24.0f + pathW), row.h},
                 {12.0f}, theme::muted);
        }
      }
      g.popClip();

      if (contentH_ > body.h) {
        float th = std::max(28.0f, body.h * body.h / contentH_);
        float ty = body.y + (body.h - th) * (scroll_ / (contentH_ - body.h));
        g.fillRound({body.right() - 6.0f, ty + 2.0f, 4.0f, th - 4.0f}, 2.0f, theme::ruleStrong);
      }
    }

    if (!toast_.empty()) {
      float tw = g.measure(toast_, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 28.0f;
      RectF tr{(width_ - tw) * 0.5f, height_ - 50.0f, tw, 32.0f};
      g.fillRound(tr, 8.0f, theme::paper4);
      g.strokeRound(tr, 8.0f, theme::accent);
      g.text(toast_, tr, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink, TextAlign::Center);
    }

    g.strokeRect({0.5f, 0.5f, width_ - 1.0f, height_ - 1.0f}, theme::rule, 1.0f);
    if (!gfx_.endDraw()) invalidate();
  }

  LRESULT handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
      case WM_NCHITTEST: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd_, &pt);
        float x = px2dip(pt.x), y = px2dip(pt.y);
        if (y >= 0.0f && y < theme::headerHeight) {
          if (capClose_.contains(x, y) || capMin_.contains(x, y)) return HTCLIENT;
          return HTCAPTION;
        }
        return HTCLIENT;
      }
      case WM_DROPFILES: {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        UINT len = DragQueryFileW(drop, 0, nullptr, 0);
        if (len > 0) {
          std::wstring p(len, L'\0');
          DragQueryFileW(drop, 0, p.data(), len + 1);
          startScan(p);
        }
        DragFinish(drop);
        return 0;
      }
      case WM_MOUSEMOVE: {
        mouseX_ = px2dip(GET_X_LPARAM(lp));
        mouseY_ = px2dip(GET_Y_LPARAM(lp));
        if (!tracking_) {
          TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, hwnd_, 0};
          tracking_ = TrackMouseEvent(&t) != FALSE;
        }
        const Hit* h = hitAt(mouseX_, mouseY_);
        SetCursor(LoadCursorW(nullptr, (h && h->enabled) ? IDC_HAND : IDC_ARROW));
        invalidate();
        return 0;
      }
      case WM_MOUSELEAVE:
        tracking_ = false;
        mouseX_ = mouseY_ = -1.0f;
        pressedId_.clear();
        invalidate();
        return 0;
      case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) return TRUE;
        break;
      case WM_LBUTTONDOWN: {
        float x = px2dip(GET_X_LPARAM(lp)), y = px2dip(GET_Y_LPARAM(lp));
        if (const Hit* h = hitAt(x, y); h && h->enabled) {
          pressedId_ = h->id;
          SetCapture(hwnd_);
          invalidate();
        }
        return 0;
      }
      case WM_LBUTTONUP: {
        float x = px2dip(GET_X_LPARAM(lp)), y = px2dip(GET_Y_LPARAM(lp));
        if (GetCapture() == hwnd_) ReleaseCapture();
        std::string was = pressedId_;
        pressedId_.clear();
        if (!was.empty()) {
          if (const Hit* h = hitAt(x, y); h && h->enabled && h->id == was && h->act) h->act();
        }
        invalidate();
        return 0;
      }
      case WM_MOUSEWHEEL: {
        float delta = GET_WHEEL_DELTA_WPARAM(wp) * (60.0f / WHEEL_DELTA);
        scroll_ = std::max(0.0f, scroll_ - delta);
        invalidate();
        return 0;
      }
      case WM_SCAN_DONE: {
        auto* rep = reinterpret_cast<WatermarkReport*>(lp);
        if (rep) {
          report_ = std::move(*rep);
          delete rep;
          hasReport_ = true;
        }
        scanning_ = false;
        invalidate();
        return 0;
      }
      case WM_TIMER:
        KillTimer(hwnd_, 1);
        toast_.clear();
        invalidate();
        return 0;
      case WM_SIZE:
        gfx_.resize(LOWORD(lp), HIWORD(lp));
        invalidate();
        return 0;
      case WM_DPICHANGED: {
        gfx_.setDpi(static_cast<float>(HIWORD(wp)));
        auto* r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
      }
      case WM_ERASEBKGND: return 1;
      case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd_, &ps);
        paint();
        EndPaint(hwnd_, &ps);
        return 0;
      }
      case WM_DESTROY:
        if (worker_.joinable()) worker_.join();
        gfx_.shutdown();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
  }

  static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    InspectorWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
      auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
      self = static_cast<InspectorWindow*>(cs->lpCreateParams);
      self->hwnd_ = h;
      SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
      self = reinterpret_cast<InspectorWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    }
    return self ? self->handle(msg, wp, lp) : DefWindowProcW(h, msg, wp, lp);
  }

  std::wstring initialPath_;
  HWND hwnd_ = nullptr;
  Gfx gfx_;
  float width_ = 0.0f, height_ = 0.0f;
  float mouseX_ = -1.0f, mouseY_ = -1.0f;
  bool tracking_ = false;
  RectF capMin_, capClose_, listRect_;
  std::vector<Hit> hits_;
  std::string pressedId_;
  bool scanning_ = false;
  bool hasReport_ = false;
  std::wstring scanningPath_;
  WatermarkReport report_;
  float scroll_ = 0.0f, contentH_ = 0.0f;
  std::wstring toast_;
  std::thread worker_;
};

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  bool cliMode = false;
  std::wstring targetPath;
  if (argv) {
    for (int i = 1; i < argc; ++i) {
      std::wstring a = argv[i];
      if (a == L"--cli" || a == L"-c") cliMode = true;
      else if (targetPath.empty()) targetPath = a;
    }
    LocalFree(argv);
  }

  if (cliMode) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    bool redirected = (hOut != nullptr && hOut != INVALID_HANDLE_VALUE && GetFileType(hOut) != FILE_TYPE_UNKNOWN && !GetConsoleMode(hOut, &mode));
    if (!redirected && AttachConsole(ATTACH_PARENT_PROCESS)) {
      hOut = GetStdHandle(STD_OUTPUT_HANDLE);
      SetConsoleOutputCP(CP_UTF8);
    }
    auto writeOut = [&](const std::string& s) {
      if (hOut && hOut != INVALID_HANDLE_VALUE && !s.empty()) {
        DWORD written = 0;
        WriteFile(hOut, s.data(), static_cast<DWORD>(s.size()), &written, nullptr);
      }
    };
    if (targetPath.empty()) {
      writeOut("Usage: RenNodeInspector.exe --cli <file-or-game-folder>\n");
      CoUninitialize();
      return 1;
    }
    WatermarkReport rep = InspectWatermarkPath(targetPath);
    writeOut(Narrow(FormatWatermarkReportText(rep, true)));
    CoUninitialize();
    return rep.verifiedFreeEdition ? 0 : 2;
  }

  InspectorWindow win(targetPath);
  if (!win.create(inst)) {
    CoUninitialize();
    return 1;
  }
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  CoUninitialize();
  return 0;
}
