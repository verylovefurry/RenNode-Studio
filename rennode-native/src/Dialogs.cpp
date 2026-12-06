#include "Dialogs.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <shellapi.h>

#include "AssetFiles.h"
#include "Exporter.h"
#include "Icons.h"
#include "Js.h"
#include "Theme.h"
#include "ProjectService.h"
#include "Utf.h"

namespace {
constexpr float kHeadH = 64, kInputH = 34;
std::wstring W(const std::string& s) { return Widen(s); }

std::wstring Join(const std::vector<std::wstring>& v, const wchar_t* sep) {
  std::wstring out;
  for (size_t i = 0; i < v.size(); ++i) out += (i ? sep : L"") + v[i];
  return out;
}
std::wstring TrimW(const std::wstring& s) {
  size_t a = s.find_first_not_of(L" \t\r\n");
  if (a == std::wstring::npos) return L"";
  return s.substr(a, s.find_last_not_of(L" \t\r\n") - a + 1);
}

struct PlatformOption {
  const char* id;
  const char* label;  // shown as is unless it has Korean (then translated)
  const char* desc;
  bool web, android, translateLabel;
};
const PlatformOption kPlatforms[] = {
    {"win", "Windows (.zip)", "윈도우 전용 실행 패키지", false, false, false},
    {"mac", "macOS (.app.zip)", "맥OS 애플리케이션 패키지", false, false, false},
    {"linux", "Linux (.tar.bz2)", "리눅스 실행 패키지", false, false, false},
    {"pc", "PC 통합 (Win + Linux)", "윈도우/리눅스 공용 zip", false, false, true},
    {"market", "마켓 통합 (Win + Mac + Linux)", "스토어 배포용 올인원 패키지", false, false, true},
    {"web", "Web (RenPyWeb)", "브라우저 플레이용 웹 빌드", true, false, false},
    {"android", "Android (RAPT)", "안드로이드 APK/AAB 빌드", false, true, false},
};

// Text of the error the Electron service throws when no SDK is linked.
std::wstring NoSdkMessage(const RenpySdkInfo& sdk) {
  return tx("{0}Ren'Py SDK가 연결되지 않아 게임을 내보낼 수 없습니다. [앱 설정 → Ren'Py SDK]에서 설치하거나 연결하세요.",
            {sdk.problem.empty() ? L"" : sdk.problem + L"\n"});
}
}  // namespace

// ---------------------------------------------------------------------------------------------------
// ModalDialog

void ModalDialog::show() {
  open_ = true;
  scroll_ = 0;
  if (invalidate_) invalidate_();
}

void ModalDialog::close() {
  if (busy_) return;  // a running job reports back here
  open_ = false;
  editor_->end();
  popup_->close();
  if (invalidate_) invalidate_();
}

void ModalDialog::spinner(float cx, float cy, float r, uint32_t color) {
  float a = static_cast<float>((GetTickCount64() % 900) * 360.0 / 900.0);
  gfx_->arc(cx, cy, r, a, 270, color, 1.8f);
}

void ModalDialog::paint(float viewW, float viewH, float mouseX, float mouseY) {
  if (!open_) return;
  Gfx& g = *gfx_;
  beginForm(mouseX, mouseY);
  g.fillRect({0, 0, viewW, viewH}, 0xB8000000);  // bg-black/72
  float w = std::min(panelWidth(), viewW - 32);
  float maxH = viewH * 0.9f;
  float h = std::min(maxH, kHeadH + std::max(contentH_, 120.0f));
  panel_ = {(viewW - w) / 2, (viewH - h) / 2, w, h};
  g.fillRound(panel_, 16, theme::paper2);
  // header
  RectF head{panel_.x, panel_.y, w, kHeadH};
  clip_ = head;
  g.pushClip(panel_);
  g.fillRect(head, theme::paper3);
  g.line(head.x, head.bottom() - 0.5f, head.right(), head.bottom() - 0.5f, theme::rule);
  DrawGlyph(g, titleGlyph(), head.x + 32, head.y + kHeadH / 2, 20, titleGlyphColor());
  std::wstring sub = subtitle();
  if (sub.empty()) {
    g.text(title(), {head.x + 52, head.y, w - 110, kHeadH}, {15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  } else {
    g.text(title(), {head.x + 52, head.y + 12, w - 110, 22}, {15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(sub, {head.x + 52, head.y + 34, w - 110, 18}, {12.5f}, theme::muted);
  }
  iconButton({head.right() - 48, head.y + (kHeadH - 32) / 2, 32, 32}, Glyph::Close, busy_ ? theme::faint : theme::ink2, !busy_, [this] { close(); });
  // body
  body_ = {panel_.x, head.bottom(), w, h - kHeadH};
  clip_ = body_;
  g.pushClip(body_);
  scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, contentH_ - body_.h));
  col_ = {body_.x + 20, 0, body_.w - 40, 0};
  y_ = body_.y + 20 - scroll_;
  float start = y_;
  paintBody();
  contentH_ = y_ - start + 20;  // top padding; the last gap is the bottom padding
  g.popClip();
  g.popClip();
  g.strokeRound({panel_.x + 0.5f, panel_.y + 0.5f, panel_.w - 1, panel_.h - 1}, 16, theme::ruleStrong);
  if (contentH_ > body_.h) {
    float th = std::max(28.0f, body_.h * body_.h / contentH_);
    float ty = body_.y + (body_.h - th) * (scroll_ / (contentH_ - body_.h));
    g.fillRound({body_.right() - 6, ty + 2, 4, th - 4}, 2, theme::ruleStrong);
  }
}

bool ModalDialog::mouseDown(float x, float y) {
  if (!open_) return false;
  formMouseDown(x, y);
  return true;  // modal: the click never reaches the window behind
}

bool ModalDialog::wheel(float x, float y, float delta) {
  if (!open_) return false;
  if (body_.contains(x, y)) scroll_ = std::max(0.0f, scroll_ - delta * 0.8f);
  return true;
}

bool ModalDialog::key(UINT vk) {
  if (!open_) return false;
  if (vk == VK_ESCAPE) close();
  return true;
}

// ---------------------------------------------------------------------------------------------------
// ExportDialog

std::wstring ExportDialog::title() const { return tx("Ren'Py SDK 연동 내보내기 및 빌드"); }
std::wstring ExportDialog::subtitle() const { return tx("타이틀 화면, 공식 GUI 이미지, 노드 시나리오를 Ren'Py 8.6.1 배포 게임으로 빌드합니다."); }

void ExportDialog::show() {
  sdk_ = CurrentSdk(*h_.paths);  // refreshSdk on open
  ModalDialog::show();
}

void ExportDialog::setting(const char* key, const std::wstring& value) {
  Json* s = h_.doc->json().find("settings");
  if (!s || !s->isObject()) {
    h_.doc->json().set("settings", Json::Object());
    s = h_.doc->json().find("settings");
  }
  s->set(key, Json::String(Narrow(value)));
  h_.doc->markDirty();
  if (h_.changed) h_.changed();
}

void ExportDialog::paintBody() {
  Gfx& g = *gfx_;
  const Json& st = h_.doc->json()["settings"];
  // ---- title, build name, version
  {
    auto cells = fieldRow({tx("게임 제목"), tx("실행 파일명 (영문/숫자)"), tx("버전")}, kInputH);
    textInput("exp:title", cells[0], W(st["gameTitle"].str()), [this](const std::wstring& s) { setting("gameTitle", s); });
    textInput("exp:build", cells[1], W(st["buildName"].str()), [this](const std::wstring& s) { setting("buildName", s); }, true);
    textInput("exp:version", cells[2], W(st["version"].str()), [this](const std::wstring& s) { setting("version", s); }, true);
  }
  // ---- SDK status
  {
    RectF box = take(58);
    gap(20);
    g.fillRound(box, theme::radiusCard, theme::paper);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusCard, theme::rule);
    std::wstring bl = tx("SDK 설정");
    float bw = g.measure(bl, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 46;
    RectF btn{box.right() - 14 - bw, box.y + 13, bw, 32};
    button(btn, bl, Btn::Ghost, false, [this] {
      close();
      if (openSettings) openSettings();
    }, Glyph::Gear, true);
    float x = box.x + 14, cy = box.y + box.h / 2;
    if (sdk_.found) {
      DrawGlyph(g, Glyph::CheckCircle, x + 8, cy, 16, theme::accent);
      std::wstring ver = L"Ren'Py " + W(ShortVersion(sdk_.version));
      float vw = g.measure(ver, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 2;
      g.text(ver, {x + 22, box.y, vw, box.h}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
      g.text(sdk_.sdkPath, {x + 30 + vw, box.y, btn.x - x - 40 - vw, box.h}, {12.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
    } else {
      DrawGlyph(g, Glyph::Warning, x + 8, cy, 16, theme::accent2);
      g.text(tx("Ren'Py SDK가 연결되지 않았습니다"), {x + 22, box.y, btn.x - x - 30, box.h}, {13.0f}, theme::accent2);
    }
  }
  // ---- platforms
  {
    RectF head = take(20);
    g.text(tx("배포 플랫폼 선택 (최소 1개)"), head, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(std::to_wstring(platforms_.size()) + tx("개 선택됨"), head, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent, TextAlign::Trailing);
    gap(8);
    const size_t n = sizeof kPlatforms / sizeof kPlatforms[0];
    int rows = static_cast<int>((n + 1) / 2);
    RectF grid = take(rows * 64.0f + (rows - 1) * 8.0f);
    gap(20);
    float cw = (grid.w - 8) / 2;
    for (size_t i = 0; i < n; ++i) {
      const PlatformOption& o = kPlatforms[i];
      RectF c{grid.x + (i % 2) * (cw + 8), grid.y + (i / 2) * 72.0f, cw, 64};
      bool missing = (o.web && !sdk_.hasWebDlc) || (o.android && !sdk_.hasAndroidDlc);
      bool checked = std::find(platforms_.begin(), platforms_.end(), o.id) != platforms_.end();
      g.fillRound(c, theme::radiusCard, checked ? theme::accentSoft : theme::paper);
      g.strokeRound({c.x + 0.5f, c.y + 0.5f, c.w - 1, c.h - 1}, theme::radiusCard, checked ? theme::accent : theme::rule);
      RectF cb{c.x + 12, c.y + 14, 16, 16};
      if (checked) {
        g.fillRound(cb, 4, theme::accent);
        DrawGlyph(g, Glyph::Check, cb.x + 8, cb.y + 8, 12, theme::accentInk);
      } else {
        g.fillRound(cb, 4, theme::paper);
        g.strokeRound({cb.x + 0.5f, cb.y + 0.5f, 15, 15}, 4, theme::ruleStrong);
      }
      std::wstring label = o.translateLabel ? tx(o.label) : W(o.label);
      float lw = g.measure(label, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 2;
      g.text(label, {c.x + 38, c.y + 10, lw, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
      if (missing) {
        std::wstring b = tx("빌드 도구 필요");
        float bw = g.measure(b, {11.0f}) + 12;
        RectF badge{c.x + 44 + lw, c.y + 11, bw, 18};
        g.fillRound(badge, 4, theme::accent2Soft);
        g.text(b, badge, {11.0f}, theme::accent2, TextAlign::Center);
      }
      g.text(tx(o.desc), {c.x + 38, c.y + 33, c.w - 48, 18}, {12.5f}, theme::muted);
      if (missing) g.fillRound(c, theme::radiusCard, 0x8C101319);  // opacity-45
      else {
        std::string id = o.id;
        addHit(c, [this, id] {
          auto it = std::find(platforms_.begin(), platforms_.end(), id);
          if (it == platforms_.end()) platforms_.push_back(id);
          else platforms_.erase(it);
        });
      }
    }
  }
  // ---- actions
  {
    RectF row = take(34);
    gap(20);
    float x = row.x;
    struct Act {
      std::string id;
      std::wstring label;
      Btn style;
      Glyph glyph;
      bool needsSdk, enabled;
    };
    std::vector<Act> acts = {
        {"build", tx("선택 플랫폼 빌드 실행"), Btn::Primary, Glyph::Package, true, !platforms_.empty()},
        {"launch", tx("Ren'Py로 바로 실행"), Btn::Apricot, Glyph::Play, true, true},
        {"lint", tx("문법 검사 (Lint)"), Btn::Ghost, Glyph::Shield, true, true},
        {"export", tx("소스 폴더만 내보내기"), Btn::Ghost, Glyph::File, false, true},
    };
    for (const Act& a : acts) {
      bool withGlyph = a.id != "export";
      float w = g.measure(a.label, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + (withGlyph ? 48.0f : 30.0f);
      RectF b{x, row.y, w, 34};
      bool enabled = !busy_ && a.enabled && (!a.needsSdk || sdk_.found);
      std::string id = a.id;
      button(b, a.label, a.style, a.style == Btn::Primary, [this, id] { start(id); }, a.glyph, withGlyph, a.style == Btn::Primary ? 14.0f : 13.5f);
      if (action_ == a.id) {
        // the running action shows a spinner in place of its icon
        float gx = b.x + (b.w - (12 + 6 + g.measure(a.label, {a.style == Btn::Primary ? 14.0f : 13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}))) / 2 + 6;
        uint32_t bg = a.style == Btn::Primary ? theme::accent : a.style == Btn::Apricot ? theme::paper2 : theme::paper3;
        g.fillCircle(gx, b.y + 17, 8, bg);
        spinner(gx, b.y + 17, 6, a.style == Btn::Primary ? theme::accentInk : theme::accent2);
      }
      if (!enabled) {
        hits_.pop_back();
        g.fillRound(b, a.style == Btn::Primary ? 17.0f : theme::radiusInner, 0x8C101319);
      }
      x += w + 8;
    }
    if (!lastOutputDir_.empty()) {
      std::wstring ol = tx("결과 폴더 열기");
      float w = g.measure(ol, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 46;
      std::wstring dir = lastOutputDir_;
      // ml-auto in a wrapping row: right-aligned, on the next line when there is no room left
      RectF b{row.right() - w, row.y, w, 34};
      if (x + w > row.right()) {
        b.y = row.bottom() + 8;
        y_ = b.bottom() + 20;
      }
      button(b, ol, Btn::Ghost, false, [dir] { OpenInExplorer(dir); }, Glyph::FolderOpen, true);
    }
  }
  // ---- logs
  if (!logs_.empty()) {
    std::wstring text = Join(logs_, L"\n");
    TextStyle mono{12.5f, DWRITE_FONT_WEIGHT_NORMAL, true};
    int lines = std::max(1, g.countLines(text, col_.w - 28, mono, 20));
    float fullH = lines * 20.0f + 28;
    float h = std::min(208.0f, fullH);
    logBox_ = take(h);
    gap(20);
    g.fillRound(logBox_, theme::radiusCard, theme::paper);
    g.strokeRound({logBox_.x + 0.5f, logBox_.y + 0.5f, logBox_.w - 1, logBox_.h - 1}, theme::radiusCard, theme::rule);
    logContentH_ = fullH;
    logScroll_ = std::clamp(logScroll_, 0.0f, std::max(0.0f, fullH - h));
    RectF inner{logBox_.x + 14, logBox_.y + 14, logBox_.w - 28, logBox_.h - 28};
    g.pushClip({logBox_.x + 1, logBox_.y + 1, logBox_.w - 2, logBox_.h - 2});
    g.textBlock(text, {inner.x, inner.y - logScroll_, inner.w, lines * 20.0f}, mono, theme::ink2, 20, lines);
    g.popClip();
  }
}

void ExportDialog::start(const std::string& action) {
  if (busy_ || !h_.doc->isOpen()) return;
  if (h_.saveNow) h_.saveNow();  // exportForSdk saves the project first
  Json project = h_.doc->json();
  std::wstring dir = h_.doc->dir();
  AppPaths paths = *h_.paths;
  std::vector<std::string> plats = platforms_;
  busy_ = true;
  action_ = action;
  logScroll_ = 0;
  if (action == "export") logs_ = {tx("Ren'Py 프로젝트 폴더를 생성하는 중...")};
  else if (action == "lint") logs_ = {tx("Ren'Py SDK로 문법 검사(lint)를 실행하는 중...")};
  else if (action == "launch") logs_ = {tx("Ren'Py 엔진으로 게임을 테스트 실행합니다...")};
  else {
    std::wstring list;
    for (size_t i = 0; i < plats.size(); ++i) list += (i ? L", " : L"") + W(plats[i]);
    logs_ = {tx("선택 플랫폼({0}) 배포 빌드를 시작합니다...", {list})};
  }
  if (invalidate_) invalidate_();
  RunInBackground(h_.window, [this, action, project, dir, paths, plats]() -> std::function<void()> {
    std::vector<std::wstring> logs;
    std::wstring outDir, toastText;
    RenpySdkInfo sdk = CurrentSdk(paths);
    ExportResult ex;
    std::wstring err;
    if (!sdk.found) {
      logs = {tx("오류: {0}", {NoSdkMessage(sdk)})};
    } else if (!ExportRenpyProjectFolder(project, dir, sdk, ex, err)) {
      logs = {tx("오류: {0}", {err})};
    } else if (action == "export") {
      outDir = ex.exportDir;
      logs = {tx("Ren'Py 프로젝트 생성 완료: {0}", {ex.exportDir}), tx("생성된 항목: {0}", {Join(ex.filesWritten, L", ")})};
      toastText = tx("Ren'Py 프로젝트 폴더 생성 완료");
    } else if (action == "lint") {
      outDir = ex.exportDir;
      ProcessResult r = RunRenpyLint(sdk.sdkPath, ex.exportDir);
      logs.push_back(r.code == 0 ? tx("문법 검사 통과 (Exit Code 0)") : tx("문법 검사 오류 (Exit Code {0})", {std::to_wstring(r.code)}));
      if (!r.stdoutText.empty()) logs.push_back(Widen(r.stdoutText));
      if (!r.stderrText.empty()) logs.push_back(Widen(r.stderrText));
      toastText = r.code == 0 ? tx("Ren'Py 문법 검사 통과") : tx("문법 검사 결과를 확인해주세요.");
    } else if (action == "launch") {
      outDir = ex.exportDir;
      LaunchRenpyGame(sdk.sdkPath, ex.exportDir);
      logs = {tx("Ren'Py 실행 완료: {0}", {ex.exportDir})};
      toastText = tx("Ren'Py 게임 창이 실행되었습니다.");
    } else {
      BuildResult r = BuildRenpyPlatforms(sdk.sdkPath, ex.exportDir, dir + L"\\exported\\builds", plats);
      outDir = r.outputDir;
      logs.push_back(r.success ? tx("배포 패키지 빌드 성공") : tx("빌드 중 오류가 발생했습니다."));
      logs.push_back(tx("출력 폴더: {0}", {r.outputDir}));
      if (!r.artifacts.empty()) logs.push_back(tx("결과물: {0}", {Join(r.artifacts, L", ")}));
      for (const auto& l : r.logs) logs.push_back(Widen(l));
      toastText = r.success ? tx("게임 빌드 완료") : tx("빌드 로그를 확인해주세요.");
    }
    // CRLF from the SDK's console output shows as one break.
    for (auto& l : logs) l.erase(std::remove(l.begin(), l.end(), L'\r'), l.end());
    return [this, logs, outDir, toastText] {
      logs_ = logs;
      if (!outDir.empty()) lastOutputDir_ = outDir;
      busy_ = false;
      action_.clear();
      if (!toastText.empty() && h_.toast) h_.toast(toastText);
      if (invalidate_) invalidate_();
    };
  });
}

// ---------------------------------------------------------------------------------------------------
// SettingsDialog

std::wstring SettingsDialog::title() const { return tx("앱 설정"); }

void SettingsDialog::show() {
  sdk_ = CurrentSdk(*h_.paths);
  ModalDialog::show();
  if (!releasesLoaded_ && !releasesLoading_) {
    releasesLoading_ = true;
    RunInBackground(h_.window, [this]() -> std::function<void()> {
      std::vector<RenpyRelease> list;
      std::wstring err;
      bool ok = ListSupportedReleases(list, err);
      return [this, list, err, ok] {
        releasesLoading_ = false;
        if (ok) {
          releases_ = list;
          releasesLoaded_ = true;
          if (!list.empty() && tag_.empty()) tag_ = list[0].tag;
        } else {
          releaseError_ = err;
        }
        if (invalidate_) invalidate_();
      };
    });
  }
}

namespace {
std::wstring Mb(uint64_t bytes) { return Widen(ToFixed(static_cast<double>(bytes) / 1048576.0, 0)); }  // (n / 1048576).toFixed(0)
}  // namespace

void SettingsDialog::run(std::function<std::function<void()>(const InstallProgressFn&)> task) {
  if (busy_) return;
  busy_ = true;
  hasProgress_ = false;
  HWND window = h_.window;
  RunInBackground(window, [this, task, window]() -> std::function<void()> {
    InstallProgressFn report = [this, window](const SdkInstallProgress& p) {
      PostToUi(window, [this, p] {
        progress_ = p;
        hasProgress_ = true;
        if (invalidate_) invalidate_();
      });
    };
    std::function<void()> done = task(report);
    return [this, done] {
      busy_ = false;
      hasProgress_ = false;
      if (done) done();
      if (invalidate_) invalidate_();
    };
  });
}

std::wstring SettingsDialog::progressLabel() const {
  if (!hasProgress_) return tx("준비 중");
  std::wstring who = progress_.item.empty() ? L"" : SdkItemLabel(progress_.item) + L": ";
  if (progress_.phase == "download") return who + tx("내려받는 중 {0} / {1} MB", {Mb(progress_.received), Mb(progress_.total)});
  if (progress_.phase == "verify") return who + tx("파일 무결성 확인 중");
  if (progress_.phase == "extract") return who + tx("압축을 푸는 중");
  if (progress_.phase == "done") return who + tx("설치 완료");
  return L"";
}

double SettingsDialog::progressRatio() const {
  if (!hasProgress_) return 0;
  if (progress_.phase == "download") return (progress_.ratio < 0 ? 0 : progress_.ratio) * 0.85;
  if (progress_.phase == "verify") return 0.88;
  if (progress_.phase == "extract") return 0.94;
  if (progress_.phase == "done") return 1;
  return 0;
}

void SettingsDialog::paintBody() {
  Gfx& g = *gfx_;
  auto heading = [&](Glyph glyph, const std::wstring& text) {
    RectF r = take(22);
    DrawGlyph(g, glyph, r.x + 8, r.y + 11, 16, theme::accent);
    g.text(text, {r.x + 24, r.y, r.w - 24, r.h}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    gap(8);
  };
  // ---- language
  heading(Glyph::Languages, tx("언어"));
  {
    struct Lang {
      const char* id;
      const wchar_t* label;
    } langs[] = {{"ko", L"한국어"}, {"en", L"English"}, {"ja", L"日本語"}, {"zh-Hans", L"简体中文"}, {"zh-Hant", L"繁體中文"}};
    std::string cur = CurrentLanguage();
    std::vector<PopupItem> items;
    std::wstring shown;
    std::vector<std::string> ids;
    for (const auto& l : langs) {
      items.push_back({l.label, L"", cur == l.id});
      ids.push_back(l.id);
      if (cur == l.id) shown = l.label;
    }
    select(take(kInputH), items, shown, [this, ids, cur](int i) {
      const std::string& next = ids[static_cast<size_t>(i)];
      if (next == cur) return;
      Json cfg = ReadConfig(*h_.paths);
      cfg.set("language", Json::String(next));
      WriteConfig(*h_.paths, cfg);
      if (restartForLanguage) restartForLanguage();
    });
    gap(8);
    RectF n = take(18);
    g.text(tx("언어를 바꾸면 작업 내용을 저장한 뒤 앱을 다시 시작합니다."), n, {12.5f}, theme::faint);
    gap(24);
  }
  // ---- Ren'Py SDK
  heading(Glyph::Package, L"Ren'Py SDK");
  {
    std::wstring headline = sdk_.found ? tx("Ren'Py {0} 연결됨", {W(ShortVersion(sdk_.version))}) : tx("연결된 SDK가 없습니다");
    std::wstring detail = (sdk_.problem.empty() ? L"" : sdk_.problem + L" ") + tx("게임을 내보내려면 아래에서 SDK를 설치하거나 연결하세요.");
    int detailLines = sdk_.found ? 0 : std::max(1, g.countLines(detail, col_.w - 24, {13.0f}, 21));
    RectF box = take(12 + 22 + 6 + (sdk_.found ? 28.0f : detailLines * 21.0f) + 12);
    gap(12);
    g.fillRound(box, theme::radiusCard, sdk_.found ? theme::accentSoft : theme::accent2Soft);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusCard, sdk_.found ? theme::accent : theme::accent2);
    DrawGlyph(g, sdk_.found ? Glyph::CheckCircle : Glyph::Warning, box.x + 20, box.y + 23, 16, sdk_.found ? theme::accent : theme::accent2);
    g.text(headline, {box.x + 36, box.y + 12, box.w - 48, 22}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    if (sdk_.found) {
      float ry = box.y + 40;
      std::wstring ul = tx("연결 해제"), ol = tx("폴더 열기");
      float uw = g.measure(ul, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 42, ow = g.measure(ol, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 42;
      RectF ub{box.right() - 12 - uw, ry, uw, 26}, ob{ub.x - 8 - ow, ry, ow, 26};
      g.text(sdk_.sdkPath, {box.x + 12, ry, ob.x - box.x - 20, 26}, {12.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
      std::wstring path = sdk_.sdkPath;
      button(ob, ol, Btn::Ghost, false, [path] { OpenInExplorer(path); }, Glyph::FolderOpen, true, 12.5f);
      button(ub, ul, Btn::Ghost, false, [this] {
        std::wstring q = tx("Ren'Py SDK 연결을 해제할까요? 설치된 파일은 지워지지 않으며, 다시 연결하기 전까지 게임을 내보낼 수 없습니다.");
        if (MessageBoxW(h_.window, q.c_str(), L"RenNode Studio", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
        UnlinkSdk(*h_.paths);
        sdk_ = CurrentSdk(*h_.paths);
        if (sdkChanged) sdkChanged();
      }, Glyph::Unlink, true, 12.5f);
    } else {
      g.textBlock(detail, {box.x + 12, box.y + 40, box.w - 24, detailLines * 21.0f}, {13.0f}, theme::ink2, 21, detailLines);
    }
    if (sdk_.found) {
      // build-support parts of the linked SDK
      bool android = sdk_.hasAndroidDlc;
      std::wstring note = tx("안드로이드 빌드는 처음 한 번 Ren'Py 런처의 Android 화면에서 SDK 설치와 키 생성을 마쳐야 합니다 (Java 21 필요).");
      std::wstring ll = tx("Ren'Py 런처 열기");
      float lw = g.measure(ll, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 42;
      int noteLines = android ? std::max(1, g.countLines(note, col_.w - 24 - lw - 10, {12.5f}, 20)) : 0;
      float noteH = android ? std::max(42.0f, noteLines * 20.0f + 16) : 0;
      RectF list = take(2 * 42 + noteH);
      gap(12);
      g.fillRound(list, theme::radiusCard, theme::paper);
      g.strokeRound({list.x + 0.5f, list.y + 0.5f, list.w - 1, list.h - 1}, theme::radiusCard, theme::rule);
      struct Row {
        std::wstring label;
        bool installed;
      } rows[] = {{tx("웹 빌드 도구"), sdk_.hasWebDlc}, {tx("안드로이드 빌드 도구"), sdk_.hasAndroidDlc}};
      for (int i = 0; i < 2; ++i) {
        RectF r{list.x, list.y + i * 42.0f, list.w, 42};
        if (i) g.line(r.x, r.y + 0.5f, r.right(), r.y + 0.5f, theme::rule);
        g.text(rows[i].label, {r.x + 12, r.y, r.w - 140, r.h}, {13.0f}, theme::ink);
        if (rows[i].installed) {
          std::wstring t = tx("설치됨");
          float tw = g.measure(t, {12.5f}) + 2;
          g.text(t, {r.right() - 12 - tw, r.y, tw, r.h}, {12.5f}, theme::accent);
          DrawGlyph(g, Glyph::CheckCircle, r.right() - 22 - tw, r.y + 21, 14, theme::accent);
        } else {
          // the size of this part in the release matching the linked SDK, when known
          uint64_t size = 0;
          for (const auto& rel : releases_)
            if (rel.version == ShortVersion(sdk_.version)) size = i == 0 ? rel.webSize : rel.raptSize;
          std::wstring t = tx("설치") + (size ? L" (" + Mb(size) + L" MB)" : L"");
          float tw = g.measure(t, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 40;
          std::string addon = i == 0 ? "web" : "rapt";
          RectF b{r.right() - 12 - tw, r.y + 8, tw, 26};
          button(b, t, Btn::Ghost, false, [this, addon] {
            std::wstring sdkPath = sdk_.sdkPath;
            std::vector<RenpyRelease> known = releases_;
            AppPaths paths = *h_.paths;
            run([this, addon, sdkPath, known, paths](const InstallProgressFn& report) -> std::function<void()> {
              const RenpyRelease* rel = nullptr;
              std::string v = ShortVersion(SdkFolderVersion(sdkPath));
              for (const auto& k : known)
                if (k.version == v) rel = &k;
              std::wstring err;
              bool ok = InstallSdkAddon(sdkPath, addon, report, rel, err);
              RenpySdkInfo info = CurrentSdk(paths);
              return [this, ok, err, addon, info] {
                sdk_ = info;
                if (h_.toast) h_.toast(ok ? tx("{0}를 설치했습니다.", {SdkItemLabel(addon)}) : err);
                if (sdkChanged) sdkChanged();
              };
            });
          }, Glyph::Download, true, 12.5f);
          if (busy_) {
            hits_.pop_back();
            g.fillRound(b, theme::radiusInner, 0x8C101319);
          }
        }
      }
      if (android) {
        RectF r{list.x, list.y + 84, list.w, noteH};
        g.line(r.x, r.y + 0.5f, r.right(), r.y + 0.5f, theme::rule);
        g.textBlock(note, {r.x + 12, r.y + (noteH - noteLines * 20.0f) / 2, r.w - 34 - lw, noteLines * 20.0f}, {12.5f}, theme::muted, 20, noteLines);
        std::wstring sdkPath = sdk_.sdkPath;
        button({r.right() - 12 - lw, r.y + (noteH - 26) / 2, lw, 26}, ll, Btn::Ghost, false, [sdkPath] { LaunchRenpyLauncher(sdkPath); }, Glyph::External, true, 12.5f);
      }
    }
    // official releases
    {
      RectF l = take(20);
      g.text(tx("공식 릴리스 설치 (GitHub renpy/renpy)"), l, {13.0f}, theme::muted);
      gap(6);
      if (!releaseError_.empty()) {
        std::wstring e = tx("릴리스 목록을 불러오지 못했습니다: {0}", {releaseError_});
        int lines = std::max(1, g.countLines(e, col_.w, {13.0f}, 20));
        g.textBlock(e, take(lines * 20.0f), {13.0f}, theme::rose, 20, lines);
      } else {
        RectF row = take(kInputH);
        std::wstring il = tx("설치");
        float iw = g.measure(il, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 50;
        RectF sel{row.x, row.y, row.w - iw - 8, kInputH};
        const RenpyRelease* chosen = nullptr;
        std::vector<PopupItem> items;
        std::vector<std::string> tags;
        std::wstring shown = releasesLoaded_ ? L"" : tx("불러오는 중");
        for (size_t i = 0; i < releases_.size(); ++i) {
          const auto& r = releases_[i];
          std::wstring lbl = W(r.name) + (i == 0 ? L" · " + tx("최신") : L"") + L" (" + Mb(r.sdkSize + r.webSize + r.raptSize) + L" MB)";
          items.push_back({lbl, L"", r.tag == tag_});
          tags.push_back(r.tag);
          if (r.tag == tag_) {
            shown = lbl;
            chosen = &r;
          }
        }
        if (releasesLoaded_ && !busy_) select(sel, items, shown, [this, tags](int i) { tag_ = tags[static_cast<size_t>(i)]; });
        else {
          drawFrame(sel, false, false);
          g.text(shown, {sel.x + 10, sel.y, sel.w - 40, sel.h}, {14.0f}, theme::faint);
        }
        RectF ib{row.right() - iw, row.y, iw, kInputH};
        button(ib, il, Btn::Primary, true, [this] {
          const RenpyRelease* rel = nullptr;
          for (const auto& r : releases_)
            if (r.tag == tag_) rel = &r;
          if (!rel) return;
          RenpyRelease release = *rel;
          AppPaths paths = *h_.paths;
          run([this, release, paths](const InstallProgressFn& report) -> std::function<void()> {
            std::wstring sdkPath, err;
            std::vector<std::string> missing;
            bool ok = InstallRelease(release, paths.sdkInstallRoot, report, sdkPath, missing, err);
            RenpySdkInfo info = ok ? LinkSdk(paths, sdkPath) : CurrentSdk(paths);
            return [this, ok, err, info] {
              sdk_ = info;
              if (h_.toast) h_.toast(ok ? tx("Ren'Py {0}을(를) 설치하고 연결했습니다.", {W(ShortVersion(info.version))}) : err);
              if (sdkChanged) sdkChanged();
            };
          });
        }, Glyph::Download, true, 14);
        if (!chosen || busy_) {
          hits_.pop_back();
          g.fillRound(ib, 17, 0x8C101319);
        }
      }
      gap(12);
    }
    // progress of a running install
    if (busy_) {
      RectF bar = take(8);
      g.fillRound(bar, 4, theme::paper3);
      g.fillRound({bar.x, bar.y, std::max(8.0f, bar.w * static_cast<float>(progressRatio())), 8}, 4, theme::accent);
      gap(6);
      RectF l = take(20);
      spinner(l.x + 7, l.y + 10, 6, theme::muted);
      g.text(progressLabel(), {l.x + 20, l.y, l.w - 20, l.h}, {12.5f}, theme::muted);
      gap(12);
    }
    // install from a downloaded archive, or link an extracted SDK folder
    RectF frow = take(34);
    auto halves = split(frow, 2, 8);
    gap(8);
    button(halves[0], tx("내려받은 설치 파일(.exe)"), Btn::Ghost, false, [this] {
      auto files = PickFiles(h_.window, tx("내려받은 설치 파일(.exe)"), L"Ren'Py SDK (renpy-*-sdk.7z.exe)", L"*.exe", false);
      if (files.empty()) return;
      std::wstring exe = files[0];
      AppPaths paths = *h_.paths;
      run([this, exe, paths](const InstallProgressFn& report) -> std::function<void()> {
        std::wstring sdkPath, err;
        bool verified = false;
        std::vector<std::string> missing;
        bool ok = InstallFromArchive(exe, paths.sdkInstallRoot, report, sdkPath, verified, missing, err);
        RenpySdkInfo info = ok ? LinkSdk(paths, sdkPath) : CurrentSdk(paths);
        return [this, ok, err, info, verified] {
          sdk_ = info;
          if (h_.toast)
            h_.toast(!ok ? err
                         : verified ? tx("Ren'Py {0}을(를) 설치하고 연결했습니다.", {W(ShortVersion(info.version))})
                                    : tx("Ren'Py {0}을(를) 설치했습니다. 오프라인이라 공식 파일과의 대조는 건너뛰었습니다.", {W(ShortVersion(info.version))}));
          if (sdkChanged) sdkChanged();
        };
      });
    }, Glyph::Package, true);
    if (busy_) {
      hits_.pop_back();
      g.fillRound(halves[0], theme::radiusInner, 0x8C101319);
    }
    RectF fb = halves[1];
    button(fb, tx("압축을 푼 SDK 폴더"), Btn::Ghost, false, [this] {
      std::wstring dir = PickFolder(h_.window, tx("압축을 푼 SDK 폴더"));
      if (dir.empty()) return;
      RenpySdkInfo info = DetectRenpySdk(dir, L"", L"");
      if (!info.found) {
        if (h_.toast) h_.toast(info.problem.empty() ? tx("SDK 폴더를 찾을 수 없습니다: {0}", {dir}) : info.problem);
        return;
      }
      sdk_ = LinkSdk(*h_.paths, info.sdkPath);
      if (h_.toast) h_.toast(tx("Ren'Py {0} SDK를 연결했습니다.", {W(ShortVersion(sdk_.version))}));
      if (sdkChanged) sdkChanged();
    }, Glyph::FolderOpen, true);
    if (busy_) {
      hits_.pop_back();
      g.fillRound(fb, theme::radiusInner, 0x8C101319);
    }
    std::wstring sup = tx("지원 버전: {0}. 직접 고른 파일·폴더도 버전을 확인하며, 지원하지 않는 버전은 연결되지 않습니다.", {SupportedRangeLabel()});
    int supLines = std::max(1, g.countLines(sup, col_.w, {12.5f}, 20));
    g.textBlock(sup, take(supLines * 20.0f), {12.5f}, theme::faint, 20, supLines);
    gap(24);
  }
  // ---- App version & GitHub updates
  heading(Glyph::Download, tx("앱 버전 및 업데이트"));
  {
    RectF card = take(54);
    g.fillRound(card, theme::radiusInner, theme::paper);
    g.strokeRound({card.x + 0.5f, card.y + 0.5f, card.w - 1, card.h - 1}, theme::radiusInner, theme::rule);
    g.text(L"RenNode Studio v" + W(kAppVersion), {card.x + 14, card.y + 8, card.w - 180, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(L"github.com/" + W(kGithubOwner) + L"/" + W(kGithubRepo), {card.x + 14, card.y + 28, card.w - 180, 18}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
    std::wstring chkLbl = tx("새 버전 확인");
    float cw = g.measure(chkLbl, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 38;
    button({card.right() - 12 - cw, card.y + 11, cw, 32}, chkLbl, Btn::Ghost, false, [this] {
      if (checkForUpdates) checkForUpdates();
    }, Glyph::Download, true, 13.0f);
    gap(10);
    bool autoEnabled = h_.paths ? !IsAutoUpdateCheckDisabled(*h_.paths) : true;
    checkbox(take(24), tx("앱 실행 시 GitHub 새 버전 자동 확인"), autoEnabled, [this](bool on) {
      if (h_.paths) SetAutoUpdateCheckDisabled(*h_.paths, !on);
      if (h_.toast) h_.toast(on ? tx("자동 업데이트 알림을 다시 켰습니다.") : tx("자동 업데이트 알림을 껐습니다. 필요 시 [새 버전 확인]으로 수동 업데이트할 수 있습니다."));
    });
    gap(20);
  }

  // ---- Open-source licenses
  heading(Glyph::File, tx("오픈소스 라이선스"));
  {
    std::wstring intro = tx("이 앱에 포함된 오픈소스 소프트웨어와 각 라이선스 전문입니다. 같은 내용이 설치 폴더의 THIRD_PARTY_LICENSES.txt에도 있습니다.");
    int introLines = std::max(1, g.countLines(intro, col_.w, {12.5f}, 20));
    g.textBlock(intro, take(introLines * 20.0f), {12.5f}, theme::faint, 20, introLines);
    gap(10);
    std::wstring toggleLbl = licensesOpen_ ? tx("접기") : tx("라이선스 보기");
    float bw = g.measure(toggleLbl, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 42;
    button({col_.x, y_, bw, 30}, toggleLbl, Btn::Ghost, false, [this] {
      licensesOpen_ = !licensesOpen_;
      if (licensesOpen_ && !licensesLoaded_) {
        licensesLoaded_ = true;
        std::string raw;
        if (h_.paths && ReadFileUtf8(h_.paths->exeDir + L"\\THIRD_PARTY_LICENSES.txt", raw)) {
          licensesText_ = Widen(raw);
        } else {
          licensesText_ =
              L"RenNode Studio (Native Windows Edition)\r\n"
              L"Zero third-party runtime libraries bundled (C++20 + Windows SDK only).\r\n"
              L"Optional Ren'Py SDK downloads follow the official Ren'Py license (MIT / LGPL-2.1).";
        }
      }
    }, licensesOpen_ ? Glyph::ChevronUp : Glyph::ChevronDown, true, 13.0f);
    y_ += 38;
    if (licensesOpen_) {
      TextStyle ms{11.5f, DWRITE_FONT_WEIGHT_NORMAL, true};
      int lines = std::max(3, g.countLines(licensesText_, col_.w - 24, ms, 18));
      float h = std::min(460.0f, lines * 18.0f + 24.0f);
      RectF box = take(h);
      g.fillRound(box, theme::radiusCard, theme::paper3);
      g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusCard, theme::rule);
      g.pushClip({box.x + 8, box.y + 8, box.w - 16, box.h - 16});
      g.textBlock(licensesText_, {box.x + 12, box.y + 12, box.w - 24, lines * 18.0f}, ms, theme::ink2, 18, lines);
      g.popClip();
      gap(16);
    }
  }
}

// ---------------------------------------------------------------------------------------------------
// NewProjectDialog

std::wstring NewProjectDialog::title() const { return tx("새 미연시 프로젝트 만들기"); }

void NewProjectDialog::show() {
  name_.clear();
  template_ = Template::Blank;
  ModalDialog::show();
}

bool NewProjectDialog::key(UINT vk) {
  if (!open_) return false;
  if (busy_) return true;
  // Left / Right pick the kind like a radio group; Enter creates.
  int t = static_cast<int>(template_);
  if (vk == VK_LEFT || vk == VK_UP) template_ = static_cast<Template>((t + 2) % 3);
  else if (vk == VK_RIGHT || vk == VK_DOWN) template_ = static_cast<Template>((t + 1) % 3);
  else if (vk == VK_RETURN) create();
  else return ModalDialog::key(vk);
  if (invalidate_) invalidate_();
  return true;
}

void NewProjectDialog::paintBody() {
  Gfx& g = *gfx_;
  RectF nameBox = field(tx("프로젝트 이름"), kInputH);
  textInput("new:name", nameBox, name_, [this](const std::wstring& s) { name_ = s; }, false, nullptr, tx("예: 여름방학 미스터리"));

  struct Option {
    Template id;
    const char* title;
    const char* detail;
  } options[] = {{Template::Blank, "빈 프로젝트", "공식 기본 GUI만 포함"},
                 {Template::Tutorial, "튜토리얼", "노드별 활용 예시 (01 설명, 02 활용, 03 심화)"},
                 {Template::Import, "기존 프로젝트 불러오기", "빌드 전 .rpy 소스 폴더"}};
  TextStyle titleSt{13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, detailSt{12.5f};
  float cardW = (col_.w - 16) / 3;
  // every card as tall as the tallest one; titles and details wrap
  int titleLines = 1, detailLines = 1;
  for (const Option& o : options) {
    titleLines = std::max(titleLines, g.countLines(tx(o.title), cardW - 24, titleSt, 19));
    detailLines = std::max(detailLines, g.countLines(tx(o.detail), cardW - 24, detailSt, 17));
  }
  RectF row = take(12 + titleLines * 19.0f + 3 + detailLines * 17.0f + 12);
  auto cells = split(row, 3, 8);
  for (size_t i = 0; i < 3; ++i) {
    const Option& o = options[i];
    bool active = template_ == o.id;
    card(cells[i], active, [this, o] {
      if (!busy_) template_ = o.id;
    });
    RectF c = cells[i];
    int tl = g.countLines(tx(o.title), c.w - 24, titleSt, 19);
    g.textBlock(tx(o.title), {c.x + 12, c.y + 12, c.w - 24, tl * 19.0f}, titleSt, theme::ink, 19, tl);
    int dl = g.countLines(tx(o.detail), c.w - 24, detailSt, 17);
    g.textBlock(tx(o.detail), {c.x + 12, c.y + 12 + tl * 19.0f + 3, c.w - 24, dl * 17.0f}, detailSt, theme::muted, 17, dl);
  }
  gap();
  if (template_ == Template::Import) {
    std::wstring msg = tx("빌드된 게임(.exe, .rpa/.rpak, 원본 없는 .rpyc)과 디컴파일 도구로 복원한 소스는 저작권 보호를 위해 불러올 수 없습니다.");
    int lines = g.countLines(msg, col_.w, detailSt, 20);
    RectF r = take(lines * 20.0f);
    g.textBlock(msg, r, detailSt, theme::muted, 20, lines);
    gap();
  }

  // Cancel · primary action, right aligned
  RectF bar = take(36);
  std::wstring primary = template_ == Template::Import ? tx("폴더 선택 후 불러오기") : busy_ ? tx("만드는 중") : tx("생성하기");
  TextStyle bst{13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  float pw = g.measure(primary, bst) + 32 + (busy_ ? 22 : 0);
  RectF pr{bar.right() - pw, bar.y, pw, 36};
  button(pr, busy_ ? L"" : primary, Btn::Primary, false, [this] { create(); });
  if (busy_) {
    float tw = g.measure(primary, bst);
    float x = pr.x + (pr.w - tw - 22) / 2;
    spinner(x + 7, pr.y + 18, 6, theme::accentInk);
    g.text(primary, {x + 22, pr.y, tw + 2, pr.h}, bst, theme::accentInk);
  }
  std::wstring cancel = tx("취소");
  float cw = g.measure(cancel, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 32;
  button({pr.x - 8 - cw, bar.y, cw, 36}, cancel, Btn::Ghost, false, [this] { close(); });
  gap(20);
}

void NewProjectDialog::create() {
  if (busy_) return;
  editor_->end();
  std::wstring name = TrimW(name_);
  AppPaths paths = *h_.paths;
  std::wstring sourceDir;
  if (template_ == Template::Import) {
    sourceDir = PickFolder(h_.window, tx("불러올 Ren'Py 프로젝트 폴더 선택 (game 폴더 또는 그 상위 폴더)"));
    if (sourceDir.empty()) return;
  }
  // The open project's last edits are written before another project takes its place.
  if (h_.doc && h_.doc->isOpen() && h_.doc->dirty() && h_.saveNow) h_.saveNow();
  busy_ = true;
  if (invalidate_) invalidate_();
  Template tpl = template_;
  RunInBackground(h_.window, [this, tpl, name, paths, sourceDir]() -> std::function<void()> {
    ImportReport report;
    std::wstring err;
    bool ok = tpl == Template::Import ? ImportProjectFolder(paths, sourceDir, name, report, err) : CreateProject(paths, name, tpl == Template::Tutorial, report, err);
    auto shared = std::make_shared<ImportReport>(std::move(report));
    return [this, tpl, ok, err, shared] {
      busy_ = false;
      if (!ok) {
        if (tpl == Template::Import) {
          close();
          if (failed) failed(tx("불러오기를 할 수 없습니다"), err);
        } else if (h_.toast) {
          h_.toast(err);
        }
        if (invalidate_) invalidate_();
        return;
      }
      close();
      std::wstring projectName = W((*shared).project["name"].str());
      std::wstring message = tpl == Template::Import ? tx("'{0}' 프로젝트를 불러왔습니다", {projectName}) : tx("새 프로젝트 '{0}' 생성 완료", {projectName});
      if (created) created(std::move(*shared), message, tpl != Template::Blank);
    };
  });
}

// ---------------------------------------------------------------------------------------------------
// NoticeDialog

void NoticeDialog::open(const std::wstring& title, const std::wstring& summary, const std::vector<std::wstring>& warnings, bool ok) {
  title_ = title;
  summary_ = summary;
  warnings_ = warnings;
  ok_ = ok;
  listScroll_ = 0;
  show();
}

bool NoticeDialog::wheel(float x, float y, float delta) {
  if (!open_) return false;
  if (listContentH_ > listBox_.h && listBox_.contains(x, y)) {
    listScroll_ = std::clamp(listScroll_ - delta * 0.6f, 0.0f, listContentH_ - listBox_.h);
    return true;
  }
  return ModalDialog::wheel(x, y, delta);
}

bool NoticeDialog::key(UINT vk) {
  if (!open_) return false;
  if (vk == VK_RETURN || vk == VK_ESCAPE) close();
  return true;
}

void NoticeDialog::paintBody() {
  Gfx& g = *gfx_;
  TextStyle st{13.5f};
  int lines = std::max(1, g.countLines(summary_, col_.w, st, 22));
  g.textBlock(summary_, take(lines * 22.0f), st, theme::ink2, 22, lines);
  gap(14);
  if (!warnings_.empty()) {
    RectF head = take(20);
    DrawGlyph(g, Glyph::Warning, head.x + 7, head.y + 10, 14, theme::accent2);
    g.text(tx("확인할 내용") + L" " + std::to_wstring(warnings_.size()) + tx("건"), {head.x + 20, head.y, head.w - 20, 20}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD},
           theme::accent2);
    gap(6);
    TextStyle mono{12.5f, DWRITE_FONT_WEIGHT_NORMAL, true};
    float innerW = col_.w - 20;
    std::vector<int> counts;
    float full = 0;
    for (const auto& w : warnings_) {
      counts.push_back(std::max(1, g.countLines(w, innerW, mono, 18)));
      full += counts.back() * 18.0f + 4;
    }
    full += 16;
    float h = std::min(full, 192.0f);  // max-h-48
    listBox_ = take(h);
    listContentH_ = full;
    listScroll_ = std::clamp(listScroll_, 0.0f, std::max(0.0f, full - h));
    g.fillRound(listBox_, 8, theme::paper);
    g.strokeRound({listBox_.x + 0.5f, listBox_.y + 0.5f, listBox_.w - 1, listBox_.h - 1}, 8, theme::rule);
    g.pushClip({listBox_.x + 1, listBox_.y + 1, listBox_.w - 2, listBox_.h - 2});
    float y = listBox_.y + 10 - listScroll_;
    for (size_t i = 0; i < warnings_.size(); ++i) {
      float lh = counts[i] * 18.0f;
      if (y + lh >= listBox_.y && y <= listBox_.bottom()) g.textBlock(warnings_[i], {listBox_.x + 10, y, innerW, lh}, mono, theme::muted, 18, counts[i]);
      y += lh + 4;
    }
    g.popClip();
    if (full > h) {
      float th = std::max(24.0f, h * h / full);
      float ty = listBox_.y + (h - th) * (listScroll_ / (full - h));
      g.fillRound({listBox_.right() - 6, ty + 2, 4, th - 4}, 2, theme::ruleStrong);
    }
    gap(14);
  }
  RectF bar = take(36);
  std::wstring okText = tx("확인");
  float w = g.measure(okText, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 36;
  button({bar.right() - w, bar.y, w, 36}, okText, Btn::Primary, false, [this] { close(); });
  gap(20);
}

// ---------------------------------------------------------------------------------------------------
// Font role change

void FontChangeDialog::open(const std::wstring& roleLabel, const std::vector<std::pair<std::wstring, int>>& groups, std::function<void(bool)> apply) {
  role_ = roleLabel;
  groups_ = groups;
  apply_ = std::move(apply);
  show();
}

std::wstring FontChangeDialog::title() const {
  int total = 0;
  for (const auto& g : groups_) total += g.second;
  return tx("개별 폰트가 지정된 곳이") + L" " + std::to_wstring(total) + tx("곳 있습니다");
}

bool FontChangeDialog::key(UINT vk) {
  if (!open_) return false;
  if (vk == VK_ESCAPE) close();
  else if (vk == VK_RETURN) {
    auto apply = apply_;
    close();
    if (apply) apply(true);
  }
  return true;
}

void FontChangeDialog::paintBody() {
  Gfx& g = *gfx_;
  std::wstring msg = L"‘" + role_ + tx("’ 폰트를 바꿔도 아래 항목은 각자 지정한 폰트를 계속 씁니다. 어떻게 할까요?");
  TextStyle st{13.5f};
  int lines = std::max(1, g.countLines(msg, col_.w, st, 22));
  g.textBlock(msg, take(lines * 22.0f), st, theme::ink2, 22, lines);
  gap(12);
  RectF list = take(groups_.size() * 22.0f + 16);
  g.fillRound(list, 8, theme::paper);
  g.strokeRound({list.x + 0.5f, list.y + 0.5f, list.w - 1, list.h - 1}, 8, theme::rule);
  float y = list.y + 8;
  for (const auto& gr : groups_) {
    g.text(gr.first, {list.x + 12, y, list.w - 60, 22}, {13.0f}, theme::ink2);
    g.text(std::to_wstring(gr.second), {list.right() - 52, y, 40, 22}, {13.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted, TextAlign::Trailing);
    y += 22;
  }
  gap(16);
  auto run = [this](bool clear) {
    return [this, clear] {
      auto apply = apply_;
      close();
      if (apply) apply(clear);
    };
  };
  button(take(36), tx("모두 변경"), Btn::Primary, false, run(true));
  gap(8);
  button(take(36), tx("개별 폰트는 그대로 두고 변경"), Btn::Ghost, false, run(false));
  gap(8);
  auto cols = split(take(36), 2);
  button(cols[0], tx("변경 안 함"), Btn::Ghost, false, [this] { close(); });
  button(cols[1], tx("취소"), Btn::Ghost, false, [this] { close(); });
  gap(4);
}

// ---------------------------------------------------------------------------------------------------
// GitHub Release UpdateDialog

void UpdateDialog::open(const UpdateReleaseInfo& info) {
  info_ = info;
  error_.clear();
  dlReceived_ = 0;
  dlTotal_ = info.assetSize;
  notesScroll_ = 0;
  busy_ = false;
  show();
}

std::wstring UpdateDialog::title() const { return tx("새 버전이 출시되었습니다"); }

std::wstring UpdateDialog::subtitle() const {
  return tx("현재 버전 v{0} → 최신 버전 v{1}", {W(kAppVersion), W(info_.version)});
}

bool UpdateDialog::wheel(float x, float y, float delta) {
  if (!open_) return false;
  if (notesBox_.w > 0 && notesBox_.contains(x, y)) {
    notesScroll_ = std::max(0.0f, notesScroll_ - delta * 0.8f);
    return true;
  }
  return ModalDialog::wheel(x, y, delta);
}

bool UpdateDialog::key(UINT vk) {
  if (!open_) return false;
  if (busy_) return true;
  if (vk == VK_ESCAPE) close();  // Escape = ask again next time
  return true;
}

void UpdateDialog::startDownload() {
  if (busy_) return;
  if (info_.downloadUrl.empty()) {
    std::wstring url = info_.htmlUrl.empty() ? std::wstring(kGithubReleasesPageUrl) : W(info_.htmlUrl);
    ShellExecuteW(h_.window, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    close();
    return;
  }
  busy_ = true;
  error_.clear();
  dlReceived_ = 0;
  dlTotal_ = info_.assetSize;
  UpdateReleaseInfo infoCopy = info_;
  HWND win = h_.window;
  RunInBackground(win, [this, infoCopy, win]() -> std::function<void()> {
    std::wstring path, err;
    bool ok = DownloadUpdateInstaller(
        infoCopy,
        [this, win](uint64_t r, uint64_t t) {
          PostToUi(win, [this, r, t] {
            dlReceived_ = r;
            if (t > 0) dlTotal_ = t;
            if (invalidate_) invalidate_();
          });
        },
        path, err);
    return [this, ok, path, err] {
      busy_ = false;
      if (ok && !path.empty()) {
        if (h_.paths) SetAutoUpdateCheckDisabled(*h_.paths, false);
        auto fn = launchAndExit;
        close();
        if (fn) fn(path);
      } else {
        error_ = err.empty() ? tx("업데이트 파일을 내려받지 못했습니다.") : err;
        if (invalidate_) invalidate_();
      }
    };
  });
  if (invalidate_) invalidate_();
}

void UpdateDialog::paintBody() {
  Gfx& g = *gfx_;
  notesBox_ = {};

  // Version summary card
  {
    RectF card = take(62);
    g.fillRound(card, theme::radiusInner, theme::paper);
    g.strokeRound({card.x + 0.5f, card.y + 0.5f, card.w - 1, card.h - 1}, theme::radiusInner, theme::rule);
    std::wstring badge = L"v" + W(info_.version);
    float bw = g.measure(badge, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true}) + 18.0f;
    RectF br{card.x + 14, card.y + 12, bw, 22};
    g.fillRound(br, 5, theme::accentSoft);
    g.text(badge, br, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true}, theme::accent, TextAlign::Center);
    g.text(W(info_.title), {br.right() + 10, card.y + 12, card.right() - br.right() - 24, 22},
           {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    std::wstring meta = info_.assetName.empty()
                            ? tx("GitHub 릴리스 페이지에서 새 버전을 받을 수 있습니다.")
                            : W(info_.assetName);
    if (info_.assetSize > 0) {
      wchar_t szBuf[32];
      swprintf_s(szBuf, L" (%.1f MB)", static_cast<double>(info_.assetSize) / (1024.0 * 1024.0));
      meta += szBuf;
    }
    g.text(meta, {card.x + 14, card.y + 38, card.w - 28, 18}, {12.0f}, theme::muted);
    gap(14);
  }

  // Release notes preview
  if (!info_.notes.empty()) {
    g.text(tx("업데이트 내용"), take(20), {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::muted);
    gap(6);
    std::wstring notesW = W(info_.notes);
    TextStyle ns{13.0f};
    int lines = std::max(1, g.countLines(notesW, col_.w - 28, ns, 20));
    float fullH = lines * 20.0f + 20.0f;
    float boxH = std::min(168.0f, std::max(56.0f, fullH));
    notesBox_ = take(boxH);
    notesScroll_ = std::clamp(notesScroll_, 0.0f, std::max(0.0f, fullH - boxH));
    g.fillRound(notesBox_, theme::radiusInner, theme::paper);
    g.strokeRound({notesBox_.x + 0.5f, notesBox_.y + 0.5f, notesBox_.w - 1, notesBox_.h - 1}, theme::radiusInner, theme::rule);
    g.pushClip({notesBox_.x + 6, notesBox_.y + 6, notesBox_.w - 12, notesBox_.h - 12});
    g.textBlock(notesW, {notesBox_.x + 14, notesBox_.y + 10 - notesScroll_, notesBox_.w - 28, lines * 20.0f}, ns, theme::ink2, 20, lines);
    g.popClip();
    if (fullH > boxH) {
      float th = std::max(24.0f, boxH * boxH / fullH);
      float ty = notesBox_.y + (boxH - th) * (notesScroll_ / (fullH - boxH));
      g.fillRound({notesBox_.right() - 6, ty + 2, 4, th - 4}, 2, theme::ruleStrong);
    }
    gap(14);
  }

  // Download progress bar while busy
  if (busy_) {
    RectF bar = take(8);
    g.fillRound(bar, 4, theme::paper3);
    double ratio = (dlTotal_ > 0) ? std::clamp(static_cast<double>(dlReceived_) / static_cast<double>(dlTotal_), 0.0, 1.0) : 0.35;
    g.fillRound({bar.x, bar.y, std::max(8.0f, bar.w * static_cast<float>(ratio)), 8}, 4, theme::accent);
    gap(8);
    RectF row = take(20);
    spinner(row.x + 8, row.y + 10, 6, theme::accent);
    wchar_t progBuf[96];
    if (dlTotal_ > 0) {
      swprintf_s(progBuf, L"%.1f / %.1f MB (%d%%)", static_cast<double>(dlReceived_) / (1024.0 * 1024.0),
                 static_cast<double>(dlTotal_) / (1024.0 * 1024.0), static_cast<int>(std::lround(ratio * 100.0)));
    } else {
      swprintf_s(progBuf, L"%.1f MB", static_cast<double>(dlReceived_) / (1024.0 * 1024.0));
    }
    g.text(tx("업데이트 설치 파일 내려받는 중... ") + std::wstring(progBuf), {row.x + 22, row.y, row.w - 22, row.h}, {12.5f}, theme::ink2);
    gap(14);
  }

  // Error notice if download failed
  if (!error_.empty()) {
    int elines = std::max(1, g.countLines(error_, col_.w - 24, {12.5f}, 19));
    RectF eb = take(elines * 19.0f + 16.0f);
    g.fillRound(eb, 8, theme::roseSoft);
    g.strokeRound({eb.x + 0.5f, eb.y + 0.5f, eb.w - 1, eb.h - 1}, 8, theme::rose);
    g.textBlock(error_, {eb.x + 12, eb.y + 8, eb.w - 24, elines * 19.0f}, {12.5f}, theme::rose, 19, elines);
    gap(12);
  }

  // Action buttons: 1) 지금 업데이트 (Primary)  2) 다음에 다시 묻기  3) 이 버전 유지
  RectF primaryBtn = take(38);
  std::wstring upLbl = info_.downloadUrl.empty() ? tx("GitHub에서 새 버전 내려받기") : tx("지금 업데이트 (설치 파일 자동 실행)");
  button(primaryBtn, upLbl, Btn::Primary, true, [this] { startDownload(); }, Glyph::Download, true, 14.0f);
  if (busy_) {
    hits_.pop_back();
    g.fillRound(primaryBtn, 19, 0x8C101319);
  }
  gap(8);

  auto cols = split(take(34), 2, 8);
  button(cols[0], tx("다음에 다시 묻기"), Btn::Ghost, false, [this] { close(); });
  button(cols[1], tx("이 버전 유지"), Btn::Ghost, false, [this] {
    std::wstring msg = tx(
        "현재 버전(v{0})을 유지하면 이후 새로운 업데이트가 출시되거나 앱을 재시작해도 업데이트 알림이 자동으로 표시되지 않습니다.\n"
        "추후 업데이트하려면 [앱 설정 → 새 버전 확인]에서 수동으로 업데이트해야 합니다.\n\n"
        "이 버전을 유지하고 자동 업데이트 알림을 끌까요?",
        {W(kAppVersion)});
    if (MessageBoxW(h_.window, msg.c_str(), tx("이 버전 유지 안내").c_str(), MB_OKCANCEL | MB_ICONINFORMATION | MB_DEFBUTTON2) != IDOK) {
      return;
    }
    if (h_.paths) SetAutoUpdateCheckDisabled(*h_.paths, true);
    if (h_.toast) h_.toast(tx("현재 버전을 유지합니다. 추후 [앱 설정 → 새 버전 확인]에서 수동 업데이트할 수 있습니다."));
    close();
  });
  if (busy_) {
    hits_.pop_back();
    hits_.pop_back();
    g.fillRound(cols[0], theme::radiusInner, 0x8C101319);
    g.fillRound(cols[1], theme::radiusInner, 0x8C101319);
  }
  gap(6);
}
