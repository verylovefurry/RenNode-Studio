#include "AssetView.h"

#include <algorithm>
#include <cmath>

#include "AnimatedImages.h"
#include "App.h"
#include "AssetFiles.h"
#include "Icons.h"
#include "RenpyCompiler.h"
#include "Theme.h"
#include "Utf.h"

namespace {
constexpr float kTabsH = 44, kPad = 20, kGap = 20, kInputH = 34;
const wchar_t kImagePatterns[] = L"*.png;*.jpg;*.jpeg;*.webp;*.gif;*.bmp;*.avif;*.svg";
const wchar_t kAudioPatterns[] = L"*.ogg;*.opus;*.mp3;*.wav;*.flac;*.m4a;*.aac";
const wchar_t kVideoPatterns[] = L"*.webm;*.mp4;*.ogv;*.ogg";

std::wstring W(const std::string& s) { return Widen(s); }
std::string N(const std::wstring& s) { return Narrow(s); }

std::wstring Trim(const std::wstring& s) {
  size_t a = s.find_first_not_of(L" \t\r\n　");
  if (a == std::wstring::npos) return L"";
  size_t b = s.find_last_not_of(L" \t\r\n　");
  return s.substr(a, b - a + 1);
}

// "a, b,, c" → ["a", "b", "c"]
Json SplitTags(const std::wstring& s) {
  Json out = Json::Array();
  size_t start = 0;
  while (start <= s.size()) {
    size_t comma = s.find(L',', start);
    std::wstring part = Trim(s.substr(start, comma == std::wstring::npos ? std::wstring::npos : comma - start));
    if (!part.empty()) out.push(Json::String(N(part)));
    if (comma == std::wstring::npos) break;
    start = comma + 1;
  }
  return out;
}

uint32_t ParseHexColor(const std::string& s, uint32_t fallback) {
  unsigned r, g, b;
  if (s.size() == 7 && s[0] == '#' && sscanf_s(s.c_str() + 1, "%02x%02x%02x", &r, &g, &b) == 3) return 0xFF000000u | (r << 16) | (g << 8) | b;
  return fallback;
}

std::string NewId(const char* prefix) { return std::string(prefix) + Base36Now(); }

int GridColumns(float viewW, int sm, int md, int lg, int xl) {
  // Tailwind breakpoints of the Electron grid classes, measured on the window like CSS media queries.
  if (viewW >= 1024) return xl;
  if (viewW >= 768) return lg;
  if (viewW >= 640) return md;
  return sm;
}

std::wstring FormatMediaTime(double sec) {
  if (!std::isfinite(sec) || sec < 0) sec = 0;
  int total = static_cast<int>(std::floor(sec));
  wchar_t buf[32];
  swprintf_s(buf, L"%d:%02d", total / 60, total % 60);
  return buf;
}

void DrawPauseBars(Gfx& g, float cx, float cy, float size, uint32_t color) {
  float w = std::max(2.0f, size * 0.22f), h = size * 0.72f, gap = size * 0.16f;
  g.fillRound({cx - gap - w, cy - h / 2, w, h}, 1.0f, color);
  g.fillRound({cx + gap, cy - h / 2, w, h}, 1.0f, color);
}
}  // namespace

// ---------------------------------------------------------------------------------------------------
// Data

void AssetView::stopMedia() {
  videoPlayer_.stop();
  activeVideoId_.clear();
  if (h_.audio) h_.audio->stopPreview();
}

void AssetView::projectChanged() {
  stopMedia();
  for (int i = 0; i < SubCount; ++i) scroll_[i] = 0;
  listScroll_ = 0;
  selPath_.clear();
  selectedChar_.clear();
  outfitFilter_ = tx("전체");
  audioFolder_ = tx("전체");
  audioCat_ = "all";
}

Json& AssetView::array(const char* keyName) {
  Json* a = project().find(keyName);
  if (!a || !a->isArray()) {
    project().set(keyName, Json::Array());
    a = project().find(keyName);
  }
  return *a;
}

Json* AssetView::findById(const char* arrayKey, const std::string& id) {
  for (Json& x : array(arrayKey).items())
    if (x["id"].str() == id) return &x;
  return nullptr;
}

void AssetView::touched() {
  h_.doc->markDirty();
  if (h_.changed) h_.changed();
  if (invalidate_) invalidate_();
}

bool AssetView::importFile(const std::string& kind, const std::wstring& source, std::string& rel) {
  std::wstring err;
  if (ImportAssetFile(h_.doc->dir(), kind, source, rel, err)) return true;
  if (h_.toast) h_.toast(err);
  return false;
}

std::vector<std::wstring> AssetView::pickImages(bool multiple) {
  return PickFiles(h_.owner, tx("이미지 추가"), tx("이미지"), kImagePatterns, multiple);
}

void AssetView::removeById(const char* arrayKey, const std::string& id, bool prune) {
  auto& v = array(arrayKey).items();
  v.erase(std::remove_if(v.begin(), v.end(), [&](const Json& x) { return x["id"].str() == id; }), v.end());
  if (prune) PruneAnimations(project());
  touched();
}

void AssetView::rename(const std::string& path, const std::wstring& name) {
  std::string next;
  std::wstring err;
  if (!RenameAssetFile(h_.doc->dir(), path, name, next, err)) {
    if (h_.toast) h_.toast(err);
    return;
  }
  if (next != path) {
    ReplaceStringDeep(project(), path, next);
    if (Json* anims = project().find("animations"); anims && anims->isObject())
      for (auto& m : anims->members())
        if (m.first == path) m.first = next;
    gfx_->forgetImage(h_.doc->assetPath(path));
    if (h_.audio) h_.audio->forgetFile(h_.doc->assetPath(path));
    if (videoPlayer_.isOpen() && videoPlayer_.path() == h_.doc->assetPath(path)) {
      videoPlayer_.stop();
      activeVideoId_.clear();
    }
    h_.doc->markDirty();
    if (h_.saveNow) h_.saveNow();  // the file on disk already has the new name
    if (h_.pathsChanged) h_.pathsChanged();
  }
  selPath_ = next;
  renameDraft_ = FileStemOf(next);
  if (h_.toast) h_.toast(tx("파일 이름을 '{0}'(으)로 바꿨습니다.", {W(next.substr(next.find_last_of('/') + 1))}));
  if (invalidate_) invalidate_();
}

// ---------------------------------------------------------------------------------------------------
// Shared pieces

RectF AssetView::panel(float h, uint32_t border) {
  RectF r = take(h);
  gfx_->fillRound(r, theme::radiusCard, theme::paper2);
  gfx_->strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusCard, border ? border : theme::rule, border ? 1.5f : 1.0f);
  gap(kGap);
  return {r.x + 16, r.y + 16, r.w - 32, r.h - 32};
}

void AssetView::warnBadge(float x, float y, float size) {
  // Yellow triangle with a black exclamation mark.
  float k = size / 24;
  std::vector<D2D1_POINT_2F> tri{D2D1::Point2F(x + 12 * k, y + 2.5f * k), D2D1::Point2F(x + 22.5f * k, y + 20.5f * k), D2D1::Point2F(x + 1.5f * k, y + 20.5f * k)};
  gfx_->polyline(tri, theme::warn, 1, true, true);
  gfx_->polyline(tri, theme::warnInk, 1.6f * k, true, false);
  gfx_->line(x + 12 * k, y + 9 * k, x + 12 * k, y + 14 * k, theme::warnInk, 2.2f * k);
  gfx_->fillCircle(x + 12 * k, y + 17.3f * k, 1.3f * k, theme::warnInk);
}

void AssetView::warnFrame(const RectF& card, const RectF& badgeAt, const std::string& path, float tipY) {
  if (!HasNonEnglishName(path)) return;
  gfx_->strokeRound({card.x + 1, card.y + 1, card.w - 2, card.h - 2}, theme::radiusCard, theme::rose, 2);
  warnBadge(badgeAt.x, badgeAt.y, 20);
  if (card.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_)) {
    tipShown_ = true;
    tipRect_ = {card.x + 8, tipY, std::max(220.0f, card.w - 16), 0};
  }
}

void AssetView::fileBar(const std::vector<std::string>& paths) {
  if (selPath_.empty() || std::find(paths.begin(), paths.end(), selPath_) == paths.end()) return;
  bool warn = HasNonEnglishName(selPath_);
  RectF in = panel(30 + 24, warn ? theme::rose : theme::accent);
  Gfx& g = *gfx_;
  float x = in.x;
  std::wstring lbl = tx("파일 이름");
  float lw = g.measure(lbl, {12.5f}) + 4;
  g.text(lbl, {x, in.y, lw, 30}, {12.5f}, theme::muted);
  x += lw + 10;
  if (warn) {
    warnBadge(x, in.y + 6, 18);
    x += 28;
  }
  std::wstring ext = FileExtOf(selPath_);
  std::wstring renameLabel = tx("이름 바꾸기");
  float bw = g.measure(renameLabel, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 46;
  float extW = g.measure(ext, {13.0f, DWRITE_FONT_WEIGHT_NORMAL, true}) + 4;
  float inputW = std::clamp(in.right() - x - extW - bw - 50, 220.0f, 576.0f);
  std::string path = selPath_;
  RectF box{x, in.y - 2, inputW, kInputH};
  textInput(key("rename"), box, renameDraft_, [this](const std::wstring& s) { renameDraft_ = s; }, true);
  fields_.back().spec.onCommit = [this, path](const std::wstring& s, bool enter) {
    renameDraft_ = s;
    std::wstring t = Trim(s);
    if (enter && !t.empty() && t != FileStemOf(path)) rename(path, t);
  };
  g.text(ext, {box.right() + 4, in.y, extW, 30}, {13.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
  float bx = box.right() + 8 + extW;
  std::wstring t = Trim(renameDraft_);
  bool changed = !t.empty() && t != FileStemOf(path);
  RectF rb{bx, in.y, bw, 30};
  if (changed) {
    button(rb, renameLabel, Btn::Primary, true, [this, path] { rename(path, Trim(renameDraft_)); }, Glyph::Pencil, true, 13);
  } else {
    // .btn-primary:disabled
    g.fillRound(rb, 15, 0x5987C8A7);
    DrawGlyph(g, Glyph::Pencil, rb.x + 20, rb.y + 15, 12, 0x99031110);
    g.text(renameLabel, {rb.x + 32, rb.y, rb.w - 36, 30}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, 0x99031110);
  }
  iconButton({rb.right() + 6, in.y + 1, 28, 28}, Glyph::Close, theme::ink2, true, [this] { selPath_.clear(); });
}

void AssetView::beginScroll(const RectF& area) {
  clip_ = area;
  gfx_->pushClip(area);
  contentH_[sub_] = std::max(contentH_[sub_], 1.0f);
  scroll_[sub_] = std::clamp(scroll_[sub_], 0.0f, std::max(0.0f, contentH_[sub_] - area.h));
  col_ = {area.x + kPad, 0, area.w - kPad * 2, 0};
  y_ = area.y + kPad - scroll_[sub_];
}

void AssetView::endScroll(const RectF& area) {
  contentH_[sub_] = y_ + scroll_[sub_] - area.y + kPad - kGap;
  gfx_->popClip();
  if (contentH_[sub_] > area.h) {
    float th = std::max(28.0f, area.h * area.h / contentH_[sub_]);
    float ty = area.y + (area.h - th) * (scroll_[sub_] / (contentH_[sub_] - area.h));
    gfx_->fillRound({area.right() - 6, ty + 2, 4, th - 4}, 2, theme::ruleStrong);
  }
}

// ---------------------------------------------------------------------------------------------------
// Painting

void AssetView::paint(const RectF& bounds, float mouseX, float mouseY) {
  bounds_ = bounds;
  beginForm(mouseX, mouseY);
  tipShown_ = false;
  tabTip_.clear();
  if (!defaultsSet_) {
    newOutfit_ = tx("기본복");
    newPose_ = tx("기본");
    newExpression_ = tx("미소");
    outfitFilter_ = tx("전체");
    bgFolder_ = tx("야외");
    bgTags_ = tx("낮, 배경");
    audioFolder_ = tx("전체");
    uploadAudioFolder_ = tx("일상");
    uploadAudioTags_ = tx("밝음");
    defaultsSet_ = true;
  }
  gfx_->fillRect(bounds, theme::paper);
  RectF bar{bounds.x, bounds.y, bounds.w, kTabsH};
  clip_ = bar;
  paintTabs(bar);
  RectF area{bounds.x, bar.bottom(), bounds.w, bounds.h - kTabsH};
  switch (sub_) {
    case Characters: paintCharacters(area); break;
    case Backgrounds: paintBackgrounds(area); break;
    case Images: paintImages(area); break;
    case Audio: paintAudio(area); break;
    case Video: paintVideo(area); break;
    default: break;
  }
  if (tipShown_) {
    std::wstring tip = tx("파일 이름이 영어가 아닙니다. 이대로도 미리보기는 작동하지만, 게임을 내보낼 때 오류가 발생할 수 있습니다.");
    TextStyle st{12.0f};
    float w = std::min(tipRect_.w, 360.0f);
    int lines = std::max(1, gfx_->countLines(tip, w - 20, st, 17));
    RectF r{tipRect_.x, tipRect_.y, w, lines * 17.0f + 16};
    gfx_->fillRound(r, 6, theme::paper4);
    gfx_->strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, 6, theme::rose);
    gfx_->textBlock(tip, {r.x + 10, r.y + 8, r.w - 20, lines * 17.0f}, st, theme::ink, 17, lines);
  }
  if (!tabTip_.empty()) {
    Gfx& g = *gfx_;
    TextStyle st{11.5f, DWRITE_FONT_WEIGHT_MEDIUM};
    float tw = g.measure(tabTip_, st) + 16.0f;
    float txPos = std::clamp(tabTipAnchor_.x + tabTipAnchor_.w * 0.5f - tw * 0.5f, bounds.x + 8.0f,
                             std::max(bounds.x + 8.0f, bounds.right() - tw - 8.0f));
    RectF r{txPos, tabTipAnchor_.bottom() + 6.0f, tw, 24.0f};
    g.fillRound({r.x, r.y + 2.0f, r.w, r.h}, 6.0f, 0x44000000);
    g.fillRound(r, 6.0f, theme::paper4);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f}, 6.0f, theme::ruleStrong);
    g.text(tabTip_, r, st, theme::ink, TextAlign::Center);
  }
}

void AssetView::paintTabs(const RectF& bar) {
  Gfx& g = *gfx_;
  g.fillRect(bar, theme::paper2);
  g.line(bar.x, bar.bottom() - 0.5f, bar.right(), bar.bottom() - 0.5f, theme::rule);
  const Json& p = project();
  struct T {
    Sub sub;
    std::wstring label;
    std::wstring countText;
    Glyph glyph;
  } tabs[] = {{Characters, tx("캐릭터 ({0})", {std::to_wstring(p["characters"].size())}), std::to_wstring(p["characters"].size()), Glyph::User},
              {Backgrounds, tx("배경 BG ({0})", {std::to_wstring(p["backgrounds"].size())}), std::to_wstring(p["backgrounds"].size()), Glyph::Image},
              {Images, tx("기타 이미지 ({0})", {std::to_wstring(p["images"].size())}), std::to_wstring(p["images"].size()), Glyph::Image},
              {Audio, tx("사운드/보이스 ({0})", {std::to_wstring(p["audio"].size())}), std::to_wstring(p["audio"].size()), Glyph::Music},
              {Video, tx("비디오 컷신 ({0})", {std::to_wstring(p["videos"].size())}), std::to_wstring(p["videos"].size()), Glyph::Film}};
  TextStyle st{13.5f, DWRITE_FONT_WEIGHT_MEDIUM};
  TextStyle stCnt{12.0f, DWRITE_FONT_WEIGHT_MEDIUM, true};
  float fullTabsW = 0.0f;
  for (const T& t : tabs) fullTabsW += g.measure(t.label, st) + 46.0f + 4.0f;

  static const char* kinds[] = {"characters", "bg", "images", "audio", "video"};
  std::wstring openLbl = tx("폴더 열기");
  float openFullW = g.measure(openLbl, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 44.0f;
  float availW = std::max(0.0f, bar.w - 40.0f);
  bool compactOpen = (fullTabsW + 12.0f + openFullW > availW);
  float openW = compactOpen ? 30.0f : openFullW;
  bool compactTabs = (fullTabsW + 12.0f + openW > availW);

  RectF openBtn{bar.right() - 20.0f - openW, bar.y + 8.0f, openW, 28.0f};
  std::string kind = kinds[sub_];

  g.pushClip(bar);
  float x = bar.x + 20.0f;
  float maxTabsRight = openBtn.x - 10.0f;
  if (maxTabsRight > x) {
    g.pushClip({x, bar.y, maxTabsRight - x, bar.h});
    for (const T& t : tabs) {
      float w = compactTabs ? (g.measure(t.countText, stCnt) + 38.0f) : (g.measure(t.label, st) + 46.0f);
      RectF r{x, bar.y, w, bar.h};
      bool active = sub_ == t.sub, hover = r.contains(mouseX_, mouseY_);
      uint32_t c = active ? theme::ink : hover ? theme::ink2 : theme::muted;
      if (compactTabs) {
        DrawGlyph(g, t.glyph, r.x + 15.0f, r.y + r.h * 0.5f, 14.0f, active ? theme::accent : c);
        g.text(t.countText, {r.x + 26.0f, r.y, w - 30.0f, r.h}, stCnt, c);
        if (hover) {
          tabTip_ = t.label;
          tabTipAnchor_ = {r.x, r.y + 4.0f, r.w, r.h - 8.0f};
        }
      } else {
        DrawGlyph(g, t.glyph, r.x + 18.0f, r.y + r.h * 0.5f, 14.0f, c);
        g.text(t.label, {r.x + 30.0f, r.y, w - 34.0f, r.h}, st, c);
      }
      if (active) g.fillRect({r.x + 8.0f, r.bottom() - 2.0f, r.w - 16.0f, 2.0f}, theme::accent);
      Sub s = t.sub;
      addHit(r, [this, s] {
        if (sub_ != s) stopMedia();
        sub_ = s;
        selPath_.clear();
      });
      x += w + 4.0f;
    }
    g.popClip();
  }

  // Open this tab's folder in Explorer.
  if (compactOpen) {
    iconButton(openBtn, Glyph::FolderOpen, theme::ink2, true, [this, kind] { OpenInExplorer(AssetFolder(h_.doc->dir(), kind)); });
    if (openBtn.contains(mouseX_, mouseY_)) {
      tabTip_ = openLbl;
      tabTipAnchor_ = openBtn;
    }
  } else {
    button(openBtn, openLbl, Btn::Ghost, false, [this, kind] { OpenInExplorer(AssetFolder(h_.doc->dir(), kind)); }, Glyph::FolderOpen, true, 13);
  }
  g.popClip();
}

void AssetView::paintCharacters(const RectF& area) {
  Gfx& g = *gfx_;
  Json& chars = array("characters");
  Json* active = selectedChar_.empty() ? nullptr : findById("characters", selectedChar_);
  if (!active && chars.size()) active = &chars.items()[0];

  // ---- Character list
  RectF aside{area.x, area.y, 256, area.h};
  g.fillRect(aside, theme::paper2);
  g.line(aside.right() - 0.5f, aside.y, aside.right() - 0.5f, aside.bottom(), theme::rule);
  clip_ = aside;
  g.text(tx("캐릭터 목록"), {aside.x + 12, aside.y, 150, 52}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  std::wstring addLabel = tx("추가");
  float aw = g.measure(addLabel, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 40;
  button({aside.right() - 12 - aw, aside.y + 13, aw, 26}, addLabel, Btn::Primary, true, [this] {
    Json& cs = array("characters");
    size_t idx = cs.size() + 1;
    std::string id = NewId("char_");
    Json c = Json::Object();
    c.set("id", Json::String(id));
    c.set("displayName", Json::String(N(tx("새 캐릭터 {0}", {std::to_wstring(idx)}))));
    c.set("codeId", Json::String("char_" + std::to_string(idx)));
    c.set("nameColor", Json::String("#86efac"));
    c.set("sprites", Json::Array());
    cs.push(c);
    selectedChar_ = id;
    touched();
    if (h_.toast) h_.toast(tx("새 캐릭터가 추가되었습니다."));
  }, Glyph::Plus, true, 12.5f);
  g.line(aside.x, aside.y + 52.5f, aside.right() - 1, aside.y + 52.5f, theme::rule);
  RectF list{aside.x, aside.y + 53, aside.w - 1, aside.h - 53};
  clip_ = list;
  listScroll_ = std::clamp(listScroll_, 0.0f, std::max(0.0f, listH_ - list.h));
  g.pushClip(list);
  float y = list.y + 10 - listScroll_, start = y;
  for (Json& ch : chars.items()) {
    RectF r{list.x + 10, y, list.w - 20, 58};
    y += 64;
    if (r.bottom() < list.y || r.y > list.bottom()) continue;
    bool on = active == &ch;
    bool hover = r.contains(mouseX_, mouseY_);
    g.fillRound(r, theme::radiusCard, on ? theme::accentSoft : hover ? theme::paper4 : theme::paper3);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusCard, on ? theme::accent : theme::rule);
    RectF th{r.x + 8, r.y + 9, 40, 40};
    g.fillRound(th, 8, theme::paper);
    g.strokeRound({th.x + 0.5f, th.y + 0.5f, 39, 39}, 8, theme::rule);
    if (ch["sprites"].size()) g.drawImage(g.image(h_.doc->assetPath(ActiveAnimationFramePath(project(), ch["sprites"][0]["filePath"].str(), AnimNowSec())), 96), th, false);
    else DrawGlyph(g, Glyph::User, th.x + 20, th.y + 20, 16, theme::faint);
    g.text(W(ch["displayName"].str()), {r.x + 58, r.y + 10, r.w - 66, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, ParseHexColor(ch["nameColor"].str(), theme::ink));
    g.text(tx("스프라이트") + L" " + std::to_wstring(ch["sprites"].size()) + tx("개"), {r.x + 58, r.y + 31, r.w - 66, 17}, {12.0f}, theme::muted);
    std::string id = ch["id"].str();
    addHit(r, [this, id] {
      selectedChar_ = id;
      outfitFilter_ = tx("전체");
    });
  }
  listH_ = y - start + 10;
  g.popClip();

  // ---- Selected character
  RectF main{aside.right(), area.y, area.w - aside.w, area.h};
  beginScroll(main);
  if (!active) {
    g.text(tx("왼쪽에서 캐릭터를 추가하세요."), {main.x, main.y + 80, main.w, 24}, {15.5f}, theme::muted, TextAlign::Center);
    endScroll(main);
    return;
  }
  std::string cid = (*active)["id"].str();
  bool external = (*active)["external"].asBool();
  auto editChar = [this, cid](std::function<void(Json&)> fn) {
    if (Json* c = findById("characters", cid)) {
      fn(*c);
      touched();
    }
  };

  // Settings card: grid of 12 columns
  float rowH = 18 + 4 + kInputH;
  RectF in = panel(16 + rowH + 14 + rowH + (external ? 14 + 20 : 0) + 16 - 32 + 32);
  float colW = (in.w - 11 * 14) / 12;
  auto span = [&](int startCol, int cols, float top) { return RectF{in.x + startCol * (colW + 14), top, cols * colW + (cols - 1) * 14, rowH}; };
  auto labelled = [&](const RectF& cell, const std::wstring& text) {
    label({cell.x, cell.y, cell.w, 18}, text);
    return RectF{cell.x, cell.y + 22, cell.w, kInputH};
  };
  float r1 = in.y, r2 = in.y + rowH + 14;
  textInput(key("char:" + cid + ":name"), labelled(span(0, 3, r1), tx("표시 이름")), W((*active)["displayName"].str()),
            [editChar](const std::wstring& s) { editChar([s](Json& c) { c.set("displayName", Json::String(N(s))); }); });
  textInput(key("char:" + cid + ":code"), labelled(span(3, 2, r1), tx("코드 ID")), W((*active)["codeId"].str()),
            [editChar](const std::wstring& s) { editChar([s](Json& c) { c.set("codeId", Json::String(N(s))); }); }, true);
  {
    RectF cell = labelled(span(5, 2, r1), tx("이름 색상"));
    std::string color = (*active)["nameColor"].str();
    RectF sw{cell.x, cell.y + 1, 32, 32};
    g.fillRound(sw, 4, ParseHexColor(color, theme::paper));
    g.strokeRound({sw.x + 0.5f, sw.y + 0.5f, 31, 31}, 4, sw.contains(mouseX_, mouseY_) ? theme::ruleStrong : theme::rule);
    g.text(W(color), {sw.right() + 8, cell.y, cell.w - 40, kInputH}, {13.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink);
    addHit(sw, [this, color, editChar] {
      std::string next;
      if (PickColor(h_.owner, color, next)) editChar([next](Json& c) { c.set("nameColor", Json::String(next)); });
    });
  }
  {
    std::vector<PopupItem> items{{tx("프로젝트 기본 타이핑음"), L"", (*active)["defaultTypingSfxId"].str().empty()}};
    std::vector<std::string> ids{""};
    std::wstring shown = tx("프로젝트 기본 타이핑음");
    for (const Json& a : project()["audio"].items()) {
      if (a["category"].str() == "bgm") continue;
      bool sel = !(*active)["defaultTypingSfxId"].str().empty() && a["id"].str() == (*active)["defaultTypingSfxId"].str();
      if (sel) shown = W(a["name"].str());
      items.push_back({W(a["name"].str()), L"", sel});
      ids.push_back(a["id"].str());
    }
    select(labelled(span(7, 4, r1), tx("전용 타이핑 효과음")), items, shown, [ids, editChar](int i) {
      std::string v = ids[static_cast<size_t>(i)];
      editChar([v](Json& c) {
        if (v.empty()) c.erase("defaultTypingSfxId");
        else c.set("defaultTypingSfxId", Json::String(v));
      });
    });
  }
  {
    RectF cell = span(11, 1, r1);
    RectF del{cell.right() - 36, cell.y + 22, 36, kInputH};
    bool hover = del.contains(mouseX_, mouseY_);
    g.fillRound(del, theme::radiusInner, hover ? theme::paper4 : theme::paper3);
    g.strokeRound({del.x + 0.5f, del.y + 0.5f, del.w - 1, del.h - 1}, theme::radiusInner, hover ? theme::ruleStrong : theme::rule);
    DrawGlyph(g, Glyph::Trash, del.x + 18, del.y + 17, 16, theme::rose);
    addHit(del, [this, cid] {
      selectedChar_.clear();
      removeById("characters", cid, false);
    });
  }
  auto fontSelect = [&](const RectF& cell, const char* fieldName, const std::wstring& inherit) {
    std::vector<std::pair<std::string, std::wstring>> refs{{"", inherit},
                                                           {"builtin:korean", tx("한글 기본 (SourceHanSansLite, SDK 제공)")},
                                                           {"builtin:dejavu", tx("Ren'Py 기본 (DejaVuSans, 한글 미지원)")}};
    for (const Json& f : project()["fonts"].items()) refs.push_back({f["id"].str(), W(f["name"].str())});
    std::string cur = (*active)[fieldName].str();
    std::wstring shown = inherit;
    std::vector<PopupItem> items;
    std::vector<std::string> values;
    for (const auto& r : refs) {
      if (!cur.empty() && r.first == cur) shown = r.second;
      items.push_back({r.second, L"", r.first == cur});
      values.push_back(r.first);
    }
    if (external) {  // fonts of a character defined in imported code are changed in that code
      drawFrame(cell, false, false);
      g.text(shown, {cell.x + 10, cell.y, cell.w - 40, cell.h}, {14.0f}, theme::faint);
      return;
    }
    std::string f = fieldName;
    int pickIdx = -1;
    if (h_.pickSystemFont) {
      pickIdx = static_cast<int>(items.size());
      items.push_back({tx("+ 설치된 시스템 폰트에서 찾기..."), L"", false});
    }
    select(cell, items, shown, [this, values, pickIdx, f, editChar](int i) {
      if (pickIdx >= 0 && i == pickIdx && h_.pickSystemFont) {
        h_.pickSystemFont(tx("캐릭터 폰트 선택"), [f, editChar](const std::string& fid) {
          if (!fid.empty()) editChar([fid, f](Json& c) { c.set(f, Json::String(fid)); });
        });
        return;
      }
      if (i < 0 || i >= static_cast<int>(values.size())) return;
      std::string v = values[static_cast<size_t>(i)];
      editChar([v, f](Json& c) {
        if (v.empty()) c.erase(f);
        else c.set(f, Json::String(v));
      });
    });
  };
  fontSelect(labelled(span(0, 6, r2), tx("대사 폰트")), "dialogueFont", tx("프로젝트 대사 폰트"));
  fontSelect(labelled(span(6, 6, r2), tx("이름표 폰트")), "nameFont", tx("프로젝트 이름표 폰트"));
  if (external)
    g.text(tx("가져온 스크립트의 define") + L" " + W((*active)["codeId"].str()) + L" " + tx("= Character(...)로 정의된 캐릭터입니다. 폰트와 이름은 원본 코드에서 바꿔주세요."),
           {in.x, r2 + rowH + 14, in.w, 20}, {12.5f}, theme::muted);

  // Upload card
  {
    RectF up = panel(16 + rowH + 16);
    float x = up.x;
    auto smallInput = [&](const std::wstring& lbl, std::wstring& value, const std::string& k) {
      RectF cell{x, up.y, 128, rowH};
      label({cell.x, cell.y, cell.w, 18}, lbl);
      textInput(key(k), {cell.x, cell.y + 22, 128, kInputH}, value, [&value](const std::wstring& s) { value = s; });
      x += 140;
    };
    smallInput(tx("복장"), newOutfit_, "up:outfit");
    smallInput(tx("자세"), newPose_, "up:pose");
    smallInput(tx("표정"), newExpression_, "up:expr");
    std::wstring ul = tx("스프라이트 이미지 업로드");
    float bw = g.measure(ul, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 52;
    button({x, up.y + 22, bw, kInputH}, ul, Btn::Primary, true, [this, cid] {
      auto files = pickImages(false);
      if (files.empty()) return;
      std::string rel;
      if (!importFile("characters", files[0], rel)) return;
      Json* c = findById("characters", cid);
      if (!c) return;
      Json sp = Json::Object();
      sp.set("id", Json::String(NewId("sp_")));
      sp.set("outfit", Json::String(N(Trim(newOutfit_).empty() ? tx("기본복") : Trim(newOutfit_))));
      sp.set("pose", Json::String(N(Trim(newPose_).empty() ? tx("기본") : Trim(newPose_))));
      sp.set("expression", Json::String(N(Trim(newExpression_).empty() ? tx("기본") : Trim(newExpression_))));
      sp.set("filePath", Json::String(rel));
      sp.set("tags", Json::Array());
      if (!c->find("sprites") || !(*c)["sprites"].isArray()) c->set("sprites", Json::Array());
      c->find("sprites")->push(sp);
      std::wstring animErr;
      int animFrames = RegisterProjectAnimation(h_.doc->dir(), project(), rel, animErr);
      touched();
      if (animFrames < 0 && h_.toast) h_.toast(animErr);
      else if (animFrames > 0 && h_.toast) h_.toast(tx("움직이는 이미지 프레임 {0}개를 준비했습니다.", {std::to_wstring(animFrames)}));
      else if (h_.toast) h_.toast(tx("{0} 스프라이트 등록 완료", {W((*c)["displayName"].str())}));
    }, Glyph::Upload, true, 14);
  }

  // Outfit filter
  std::vector<std::wstring> outfits{tx("전체")};
  for (const Json& sp : (*active)["sprites"].items()) {
    std::wstring o = W(sp["outfit"].str());
    if (std::find(outfits.begin(), outfits.end(), o) == outfits.end()) outfits.push_back(o);
  }
  {
    float x = col_.x, rowY = y_;
    for (const auto& o : outfits) {
      float w = g.measure(o, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 26;
      if (x + w > col_.right() && x > col_.x) {
        x = col_.x;
        rowY += 34;
      }
      bool on = outfitFilter_ == o;
      button({x, rowY, w, 28}, o, on ? Btn::Apricot : Btn::Ghost, on, [this, o] { outfitFilter_ = o; });
      x += w + 6;
    }
    y_ = rowY + 28;
    gap(kGap);
  }

  // Sprites
  std::vector<std::string> paths;
  for (const Json& sp : (*active)["sprites"].items()) paths.push_back(sp["filePath"].str());
  fileBar(paths);
  std::vector<const Json*> shown;
  for (const Json& sp : (*active)["sprites"].items())
    if (outfitFilter_ == tx("전체") || W(sp["outfit"].str()) == outfitFilter_) shown.push_back(&sp);
  const float cw = 200, ch = 250 + 58, cg = 12;
  int cols = std::max(1, static_cast<int>((col_.w + cg) / (cw + cg)));
  int rows = static_cast<int>((shown.size() + cols - 1) / cols);
  RectF grid = take(rows * ch + std::max(0, rows - 1) * cg);
  gap(kGap);
  for (size_t i = 0; i < shown.size(); ++i) {
    const Json& sp = *shown[i];
    RectF c{grid.x + (i % cols) * (cw + cg), grid.y + (i / cols) * (ch + cg), cw, ch};
    if (c.bottom() < clip_.y || c.y > clip_.bottom()) continue;
    std::string path = sp["filePath"].str(), sid = sp["id"].str();
    bool sel = selPath_ == path, hover = c.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
    g.fillRound(c, theme::radiusCard, theme::paper2);
    RectF img{c.x + 1, c.y + 1, 198, 248};
    g.fillRound(img, 11, theme::paper);
    g.fillRect({img.x, img.y + 20, img.w, img.h - 20}, theme::paper);
    g.drawImage(g.image(h_.doc->assetPath(ActiveAnimationFramePath(project(), path, AnimNowSec())), 400), {img.x + 8, img.y + 8, img.w - 16, img.h - 16}, false, 1, true);
    g.line(c.x, img.bottom() + 0.5f, c.right(), img.bottom() + 0.5f, theme::rule);
    g.text(W(sp["expression"].str()), {c.x + 10, img.bottom() + 10, c.w - 20, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(W(sp["outfit"].str() + " / " + sp["pose"].str()), {c.x + 10, img.bottom() + 31, c.w - 20, 17}, {12.0f}, theme::muted);
    g.strokeRound({c.x + 0.5f, c.y + 0.5f, c.w - 1, c.h - 1}, theme::radiusCard, sel ? theme::accent : theme::rule, sel ? 2.0f : 1.0f);
    addHit(c, [this, path] {
      selPath_ = path;
      renameDraft_ = FileStemOf(path);
    });
    warnFrame(c, {c.x + 8, c.y + 8, 20, 20}, path, c.y + 40);
    if (hover) {
      RectF del{c.right() - 36, c.y + 8, 28, 28};
      g.fillRound(del, 6, 0xBF000000);
      DrawGlyph(g, Glyph::Trash, del.x + 14, del.y + 14, 14, theme::rose);
      addHit(del, [this, cid, sid] {
        if (Json* chr = findById("characters", cid)) {
          if (Json* sps = chr->find("sprites"); sps && sps->isArray()) {
            auto& v = sps->items();
            v.erase(std::remove_if(v.begin(), v.end(), [&](const Json& x) { return x["id"].str() == sid; }), v.end());
            PruneAnimations(project());
            touched();
          }
        }
      });
    }
  }
  endScroll(main);
}

void AssetView::paintBackgrounds(const RectF& area) {
  Gfx& g = *gfx_;
  beginScroll(area);
  float rowH = 18 + 4 + kInputH;
  {
    RectF up = panel(16 + rowH + 16);
    label({up.x, up.y, 160, 18}, tx("폴더"));
    textInput(key("bg:folder"), {up.x, up.y + 22, 160, kInputH}, bgFolder_, [this](const std::wstring& s) { bgFolder_ = s; });
    label({up.x + 172, up.y, 240, 18}, tx("태그 (쉼표 구분)"));
    textInput(key("bg:tags"), {up.x + 172, up.y + 22, 240, kInputH}, bgTags_, [this](const std::wstring& s) { bgTags_ = s; });
    std::wstring ul = tx("배경 이미지 업로드");
    float bw = g.measure(ul, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 52;
    button({up.x + 424, up.y + 22, bw, kInputH}, ul, Btn::Primary, true, [this] {
      auto files = pickImages(false);
      if (files.empty()) return;
      std::string rel;
      if (!importFile("bg", files[0], rel)) return;
      std::wstring base = BaseNameNoExt(files[0]);
      Json bg = Json::Object();
      bg.set("id", Json::String(NewId("bg_")));
      bg.set("name", Json::String(N(base)));
      bg.set("folder", Json::String(N(Trim(bgFolder_).empty() ? tx("기본") : Trim(bgFolder_))));
      bg.set("tags", SplitTags(bgTags_));
      bg.set("filePath", Json::String(rel));
      array("backgrounds").push(bg);
      std::wstring animErr;
      int animFrames = RegisterProjectAnimation(h_.doc->dir(), project(), rel, animErr);
      touched();
      if (animFrames < 0 && h_.toast) h_.toast(animErr);
      else if (animFrames > 0 && h_.toast) h_.toast(tx("움직이는 이미지 프레임 {0}개를 준비했습니다.", {std::to_wstring(animFrames)}));
      else if (h_.toast) h_.toast(tx("배경 '{0}' 등록 완료", {base}));
    }, Glyph::Upload, true, 14);
  }
  std::vector<std::string> paths;
  for (const Json& bg : project()["backgrounds"].items()) paths.push_back(bg["filePath"].str());
  fileBar(paths);
  const Json& bgs = project()["backgrounds"];
  int cols = GridColumns(bounds_.w, 1, 2, 3, 4);
  const float cg = 16;
  float cw = (col_.w - (cols - 1) * cg) / cols, ih = cw * 9 / 16, ch = ih + 66;
  int rows = static_cast<int>((bgs.size() + cols - 1) / cols);
  RectF grid = take(rows * ch + std::max(0, rows - 1) * cg);
  gap(kGap);
  for (size_t i = 0; i < bgs.size(); ++i) {
    const Json& bg = bgs[i];
    RectF c{grid.x + (i % cols) * (cw + cg), grid.y + (i / cols) * (ch + cg), cw, ch};
    if (c.bottom() < clip_.y || c.y > clip_.bottom()) continue;
    std::string path = bg["filePath"].str(), id = bg["id"].str();
    bool sel = selPath_ == path, hover = c.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
    g.fillRound(c, theme::radiusCard, theme::paper2);
    RectF img{c.x + 1, c.y + 1, c.w - 2, ih};
    g.fillRound(img, 11, 0xFF000000);
    g.fillRect({img.x, img.y + 16, img.w, img.h - 16}, 0xFF000000);
    g.pushClip(img);
    g.drawImage(g.image(h_.doc->assetPath(ActiveAnimationFramePath(project(), path, AnimNowSec())), 480), img, true);
    g.popClip();
    g.text(W(bg["name"].str()), {c.x + 12, img.bottom() + 12, c.w - 24, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    std::string tags;
    for (const Json& t : bg["tags"].items()) tags += (tags.empty() ? "" : ", ") + t.str();
    g.text(W(bg["folder"].str() + (tags.empty() ? "" : " (" + tags + ")")), {c.x + 12, img.bottom() + 34, c.w - 24, 17}, {12.0f}, theme::muted);
    g.strokeRound({c.x + 0.5f, c.y + 0.5f, c.w - 1, c.h - 1}, theme::radiusCard, sel ? theme::accent : theme::rule, sel ? 2.0f : 1.0f);
    addHit(c, [this, path] {
      selPath_ = path;
      renameDraft_ = FileStemOf(path);
    });
    warnFrame(c, {c.x + 8, c.y + 8, 20, 20}, path, c.y + 40);
    if (hover) {
      RectF del{c.right() - 36, c.y + 8, 28, 28};
      g.fillRound(del, 6, 0xBF000000);
      DrawGlyph(g, Glyph::Trash, del.x + 14, del.y + 14, 14, theme::rose);
      addHit(del, [this, id] { removeById("backgrounds", id, true); });
    }
  }
  endScroll(area);
}

void AssetView::paintImages(const RectF& area) {
  Gfx& g = *gfx_;
  beginScroll(area);
  {
    std::wstring addLabel = tx("이미지 추가");
    float bw = g.measure(addLabel, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 52;
    std::wstring text = tx("소품, 효과, 일러스트 등 자유롭게 쓰는 이미지입니다. 코드 노드에서") + L" " + tx("show 이미지이름") + tx("으로 표시합니다.");
    float tw = col_.w - 32 - bw - 16;
    int lines = std::max(1, g.countLines(text, tw, {14.5f}, 22));
    RectF in = panel(std::max(34.0f, lines * 22.0f) + 32);
    g.textBlock(text, {in.x, in.y + std::max(0.0f, (in.h - lines * 22.0f) / 2), tw, lines * 22.0f}, {14.5f}, theme::muted, 22, lines);
    button({in.right() - bw, in.y + (in.h - kInputH) / 2, bw, kInputH}, addLabel, Btn::Primary, true, [this] {
      for (const auto& f : pickImages(true)) {
        std::string rel;
        if (!importFile("images", f, rel)) continue;
        std::wstring base = BaseNameNoExt(f);
        Json im = Json::Object();
        im.set("id", Json::String(NewId("img_") + RandomBase36(3)));
        im.set("name", Json::String(N(base)));
        im.set("imageTag", Json::String(SanitizeImageTag(N(base))));
        im.set("filePath", Json::String(rel));
        array("images").push(im);
        std::wstring animErr;
        int animFrames = RegisterProjectAnimation(h_.doc->dir(), project(), rel, animErr);
        if (animFrames < 0 && h_.toast) h_.toast(animErr);
        else if (animFrames > 0 && h_.toast) h_.toast(tx("움직이는 이미지 프레임 {0}개를 준비했습니다.", {std::to_wstring(animFrames)}));
      }
      touched();
    }, Glyph::Upload, true, 14);
  }
  const Json& images = project()["images"];
  if (!images.size()) {
    RectF r = take(80);
    g.text(tx("등록한 이미지가 없습니다."), {r.x, r.y + 30, r.w, 24}, {15.5f}, theme::muted, TextAlign::Center);
    endScroll(area);
    return;
  }
  std::vector<std::string> paths;
  for (const Json& im : images.items()) paths.push_back(im["filePath"].str());
  fileBar(paths);
  int cols = GridColumns(bounds_.w, 2, 3, 4, 5);
  const float cg = 16;
  float cw = (col_.w - (cols - 1) * cg) / cols, ch = cw + 10 + 30 + 6 + 30 + 10;
  int rows = static_cast<int>((images.size() + cols - 1) / cols);
  RectF grid = take(rows * ch + std::max(0, rows - 1) * cg);
  gap(kGap);
  const Json& anims = project()["animations"];
  for (size_t i = 0; i < images.size(); ++i) {
    const Json& im = images[i];
    RectF c{grid.x + (i % cols) * (cw + cg), grid.y + (i / cols) * (ch + cg), cw, ch};
    if (c.bottom() < clip_.y || c.y > clip_.bottom()) continue;
    std::string path = im["filePath"].str(), id = im["id"].str();
    bool sel = selPath_ == path, hover = c.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
    g.fillRound(c, theme::radiusCard, theme::paper2);
    RectF img{c.x + 1, c.y + 1, c.w - 2, cw - 2};
    g.fillRound(img, 11, theme::paper);
    g.fillRect({img.x, img.y + 16, img.w, img.h - 16}, theme::paper);
    g.drawImage(g.image(h_.doc->assetPath(ActiveAnimationFramePath(project(), path, AnimNowSec())), 320), {img.x + 8, img.y + 8, img.w - 16, img.h - 16}, false);
    g.strokeRound({c.x + 0.5f, c.y + 0.5f, c.w - 1, c.h - 1}, theme::radiusCard, sel ? theme::accent : theme::rule, sel ? 2.0f : 1.0f);
    addHit(c, [this, path] {
      selPath_ = path;
      renameDraft_ = FileStemOf(path);
    });
    bool warn = HasNonEnglishName(path);
    if (anims.isObject() && anims.find(path)) {
      std::wstring lbl = tx("움직임");
      float w = g.measure(lbl, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 12;
      RectF b{c.x + (warn ? 40.0f : 8.0f), c.y + 8, w, 22};
      g.fillRound(b, 4, theme::accent);
      g.text(lbl, b, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accentInk, TextAlign::Center);
    }
    warnFrame(c, {c.x + 8, c.y + 8, 20, 20}, path, c.y + 40);
    if (hover) {
      RectF del{c.right() - 36, c.y + 8, 28, 28};
      g.fillRound(del, 6, 0xBF000000);
      DrawGlyph(g, Glyph::Trash, del.x + 14, del.y + 14, 14, theme::rose);
      addHit(del, [this, id] { removeById("images", id, true); });
    }
    float fy = img.bottom() + 10;
    auto editImg = [this, id](std::function<void(Json&)> fn) {
      if (Json* x = findById("images", id)) {
        fn(*x);
        touched();
      }
    };
    textInput(key("img:" + id + ":name"), {c.x + 10, fy, c.w - 20, 30}, W(im["name"].str()),
              [editImg](const std::wstring& s) { editImg([s](Json& x) { x.set("name", Json::String(N(s))); }); });
    textInput(key("img:" + id + ":tag"), {c.x + 10, fy + 36, c.w - 20, 30}, W(im["imageTag"].str()),
              [editImg](const std::wstring& s) { editImg([s](Json& x) { x.set("imageTag", Json::String(N(s))); }); }, true);
    // The Ren'Py image name is cleaned up when the field is left, like the input's onBlur.
    fields_.back().spec.onCommit = [editImg](const std::wstring& s, bool) {
      editImg([s](Json& x) { x.set("imageTag", Json::String(SanitizeImageTag(N(s)))); });
    };
  }
  endScroll(area);
}

void AssetView::paintAudio(const RectF& area) {
  Gfx& g = *gfx_;
  const Json& audio = project()["audio"];

  // ---- Filters
  RectF aside{area.x, area.y, 224, area.h};
  g.fillRect(aside, theme::paper2);
  g.line(aside.right() - 0.5f, aside.y, aside.right() - 0.5f, aside.bottom(), theme::rule);
  clip_ = aside;
  float y = aside.y + 12, x = aside.x + 12, w = aside.w - 24;
  g.text(tx("카테고리"), {x, y, w, 18}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::muted);
  y += 26;
  const std::pair<const char*, const char*> cats[] = {{"all", "전체 오디오"}, {"bgm", "BGM (배경음악)"}, {"sfx", "효과음 (SFX)"}, {"voice", "보이스 (Voice)"}, {"typing", "타이핑 효과음"}};
  for (const auto& c : cats) {
    RectF r{x, y, w, 32};
    bool on = audioCat_ == c.first;
    if (on) g.fillRound(r, theme::radiusInner, theme::accentSoft);
    else if (r.contains(mouseX_, mouseY_)) g.fillRound(r, theme::radiusInner, theme::paper3);
    g.text(tx(c.second), {r.x + 10, r.y, r.w - 20, r.h}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, on ? theme::accent : theme::ink2);
    std::string k = c.first;
    addHit(r, [this, k] { audioCat_ = k; });
    y += 36;
  }
  y += 12;
  g.text(tx("폴더별 분류"), {x, y, w, 18}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::muted);
  y += 26;
  std::vector<std::wstring> folders{tx("전체")};
  for (const Json& a : audio.items()) {
    std::wstring f = a["folder"].str().empty() ? tx("기타") : W(a["folder"].str());
    if (std::find(folders.begin(), folders.end(), f) == folders.end()) folders.push_back(f);
  }
  for (const auto& f : folders) {
    RectF r{x, y, w, 32};
    bool on = audioFolder_ == f;
    if (on) g.fillRound(r, theme::radiusInner, theme::skySoft);
    else if (r.contains(mouseX_, mouseY_)) g.fillRound(r, theme::radiusInner, theme::paper3);
    DrawGlyph(g, Glyph::Folder, r.x + 17, r.y + 16, 14, on ? theme::sky : theme::ink2);
    g.text(f, {r.x + 32, r.y, r.w - 40, r.h}, {13.5f}, on ? theme::sky : theme::ink2);
    addHit(r, [this, f] { audioFolder_ = f; });
    y += 36;
  }

  // ---- List
  RectF main{aside.right(), area.y, area.w - aside.w, area.h};
  beginScroll(main);
  float rowH = 18 + 4 + kInputH;
  {
    RectF up = panel(16 + rowH + 16);
    float ux = up.x;
    label({ux, up.y, 128, 18}, tx("종류"));
    const std::pair<const char*, const char*> kinds[] = {{"bgm", "BGM"}, {"sfx", "효과음"}, {"voice", "보이스"}, {"typing", "타이핑음"}};
    std::vector<PopupItem> items;
    std::vector<std::string> vals;
    std::wstring shown;
    for (const auto& k : kinds) {
      std::wstring lbl = std::string(k.first) == "bgm" ? L"BGM" : tx(k.second);
      items.push_back({lbl, L"", uploadAudioCat_ == k.first});
      vals.push_back(k.first);
      if (uploadAudioCat_ == k.first) shown = lbl;
    }
    select({ux, up.y + 22, 128, kInputH}, items, shown, [this, vals](int i) { uploadAudioCat_ = vals[static_cast<size_t>(i)]; });
    ux += 140;
    label({ux, up.y, 144, 18}, tx("폴더"));
    textInput(key("au:folder"), {ux, up.y + 22, 144, kInputH}, uploadAudioFolder_, [this](const std::wstring& s) { uploadAudioFolder_ = s; });
    ux += 156;
    label({ux, up.y, 208, 18}, tx("상황 태그 (쉼표 구분)"));
    textInput(key("au:tags"), {ux, up.y + 22, 208, kInputH}, uploadAudioTags_, [this](const std::wstring& s) { uploadAudioTags_ = s; });
    ux += 220;
    std::wstring ul = tx("오디오 업로드");
    float bw = g.measure(ul, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 52;
    button({ux, up.y + 22, bw, kInputH}, ul, Btn::Primary, true, [this] {
      auto files = PickFiles(h_.owner, tx("오디오 업로드"), tx("오디오"), kAudioPatterns, false);
      if (files.empty()) return;
      std::string rel;
      if (!importFile("audio", files[0], rel)) return;
      std::wstring base = BaseNameNoExt(files[0]);
      Json a = Json::Object();
      a.set("id", Json::String(NewId("aud_")));
      a.set("name", Json::String(N(base)));
      a.set("category", Json::String(uploadAudioCat_));
      a.set("folder", Json::String(N(Trim(uploadAudioFolder_).empty() ? tx("기타") : Trim(uploadAudioFolder_))));
      a.set("tags", SplitTags(uploadAudioTags_));
      a.set("filePath", Json::String(rel));
      array("audio").push(a);
      touched();
      if (h_.toast) h_.toast(tx("오디오 '{0}' 등록 완료", {base}));
    }, Glyph::Upload, true, 14);
  }
  RectF search = take(kInputH);
  search.w = std::min(384.0f, col_.w);  // max-w-sm
  textInput(key("au:search"), search, audioSearch_, [this](const std::wstring& s) { audioSearch_ = s; }, false, nullptr, tx("이름, 폴더, 태그 검색..."));
  gap(16);
  std::vector<std::string> paths;
  for (const Json& a : audio.items()) paths.push_back(a["filePath"].str());
  fileBar(paths);

  std::wstring q = audioSearch_;
  CharLowerBuffW(q.data(), static_cast<DWORD>(q.size()));
  q = Trim(q);
  std::string defaultTyping = project()["settings"]["defaultTypingSfxId"].str();
  int count = 0;
  for (const Json& a : audio.items()) {
    std::wstring folder = a["folder"].str().empty() ? tx("기타") : W(a["folder"].str());
    if (audioCat_ != "all" && a["category"].str() != audioCat_) continue;
    if (audioFolder_ != tx("전체") && folder != audioFolder_) continue;
    if (!q.empty()) {
      std::string tags;
      for (const Json& t : a["tags"].items()) tags += " " + t.str();
      std::wstring hay = W(a["name"].str() + " " + a["folder"].str() + tags);
      CharLowerBuffW(hay.data(), static_cast<DWORD>(hay.size()));
      if (hay.find(q) == std::wstring::npos) continue;
    }
    ++count;
    std::string id = a["id"].str(), path = a["filePath"].str();
    std::wstring absPath = h_.doc->assetPath(path);
    bool isThisActive = h_.audio && h_.audio->previewPath() == absPath && (h_.audio->previewPlaying() || h_.audio->previewPaused());
    bool isThisPlaying = h_.audio && h_.audio->previewPath() == absPath && h_.audio->previewPlaying();
    RectF r = take(isThisActive ? 98.0f : 74.0f);
    gap(8);
    if (r.bottom() < clip_.y || r.y > clip_.bottom()) continue;
    bool sel = selPath_ == path;
    g.fillRound(r, theme::radiusCard, theme::paper2);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusCard, (sel || isThisActive) ? theme::accent : theme::rule, (sel || isThisActive) ? 2.0f : 1.0f);
    addHit(r, [this, path] {
      selPath_ = path;
      renameDraft_ = FileStemOf(path);
    });
    // Left play/pause button
    {
      RectF pb{r.x + 12, r.y + 19, 36, 36};
      bool phv = pb.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
      g.fillCircle(pb.x + 18, pb.y + 18, 18, isThisActive ? theme::accent : phv ? theme::paper4 : theme::paper3);
      if (!isThisActive) g.strokeCircle(pb.x + 18, pb.y + 18, 17.5f, phv ? theme::accent : theme::rule);
      if (isThisPlaying) DrawPauseBars(g, pb.x + 18, pb.y + 18, 14, theme::accentInk);
      else DrawGlyph(g, Glyph::Play, pb.x + 19, pb.y + 18, 14, isThisActive ? theme::accentInk : theme::ink);
      addHit(pb, [this, absPath] {
        if (!h_.audio) return;
        h_.audio->togglePreview(absPath, 0.9f);
        std::wstring err = h_.audio->previewError();
        if (!err.empty() && h_.toast) h_.toast(err);
      });
    }
    // right-hand buttons first, so the text knows its room
    float bx = r.right() - 12;
    {
      RectF del{bx - 34, r.y + 23, 34, 28};
      bool hv = del.contains(mouseX_, mouseY_);
      g.fillRound(del, theme::radiusInner, hv ? theme::paper4 : theme::paper3);
      g.strokeRound({del.x + 0.5f, del.y + 0.5f, del.w - 1, del.h - 1}, theme::radiusInner, hv ? theme::ruleStrong : theme::rule);
      DrawGlyph(g, Glyph::Trash, del.x + 17, del.y + 14, 14, theme::rose);
      addHit(del, [this, id, absPath] {
        if (h_.audio) h_.audio->forgetFile(absPath);
        removeById("audio", id, false);
      });
      bx = del.x - 6;
    }
    if (a["category"].str() != "bgm") {
      std::wstring lbl = tx("타이핑음 지정");
      float w2 = g.measure(lbl, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 40;
      std::wstring name = W(a["name"].str());
      button({bx - w2, r.y + 23, w2, 28}, lbl, Btn::Ghost, false, [this, id, name] {
        Json* s = project().find("settings");
        if (!s || !s->isObject()) {
          project().set("settings", Json::Object());
          s = project().find("settings");
        }
        s->set("defaultTypingSfxId", Json::String(id));
        touched();
        if (h_.toast) h_.toast(tx("'{0}'을(를) 기본 타이핑음으로 지정했습니다.", {name}));
      }, Glyph::Keyboard, true, 12.5f);
      bx -= w2 + 6;
    }
    // first line: name, category, folder, default typing badge
    float tx0 = r.x + 58, line1 = r.y + 12;
    std::wstring nm = W(a["name"].str());
    float nw = std::min(g.measure(nm, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 2, bx - tx0 - 160);
    g.text(nm, {tx0, line1, nw, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    float cx = tx0 + nw + 8;
    std::wstring cat = W(a["category"].str());
    float catW = g.measure(cat, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 12;
    g.fillRound({cx, line1 + 1, catW, 19}, 4, theme::paper);
    g.text(cat, {cx, line1 + 1, catW, 19}, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::sky, TextAlign::Center);
    cx += catW + 8;
    DrawGlyph(g, Glyph::Folder, cx + 6, line1 + 10, 12, theme::muted);
    float fw = g.measure(W(a["folder"].str()), {12.0f}) + 4;
    g.text(W(a["folder"].str()), {cx + 16, line1, fw, 20}, {12.0f}, theme::muted);
    cx += fw + 24;
    if (defaultTyping == id) {
      std::wstring b = tx("기본 타이핑음");
      float bw2 = g.measure(b, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 12;
      g.fillRound({cx, line1 + 1, bw2, 19}, 4, theme::accentSoft);
      g.text(b, {cx, line1 + 1, bw2, 19}, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent, TextAlign::Center);
    }
    // second line: tags and the add-tag field
    float line2 = r.y + 40, tagX = tx0;
    for (const Json& t : a["tags"].items()) {
      std::wstring tg = W(t.str());
      float tw2 = g.measure(tg, {11.5f}) + 14;
      if (tagX + tw2 > bx - 140) break;
      g.fillRound({tagX, line2 + 1, tw2, 20}, 4, theme::paper);
      g.text(tg, {tagX, line2 + 1, tw2, 20}, {11.5f}, theme::muted, TextAlign::Center);
      tagX += tw2 + 6;
    }
    {
      // borderless field like the Electron card; Enter adds the tag
      RectF tb{tagX, line2, 128, 22};
      std::string k = key("au:tag:" + id);
      bool editing = editor_->active() && editor_->key() == k;
      if (!editing) g.text(tx("+ 태그 추가 후 Enter"), {tb.x + 4, tb.y, tb.w, tb.h}, {12.0f}, theme::faint);
      TextEditor::Spec spec;
      spec.key = k;
      spec.box = {tb.x - 6, tb.y - 4, tb.w + 12, tb.h + 8};
      spec.fontSize = 12;
      spec.onChange = [](const std::wstring&) {};
      spec.onCommit = [this, id](const std::wstring& s, bool enter) {
        std::string tag = N(Trim(s));
        if (!enter || tag.empty()) return;
        if (Json* x = findById("audio", id)) {
          if (!x->find("tags") || !(*x)["tags"].isArray()) x->set("tags", Json::Array());
          for (const Json& t : (*x)["tags"].items())
            if (t.str() == tag) return;
          x->find("tags")->push(Json::String(tag));
          touched();
        }
      };
      fields_.push_back({spec, clip_});
    }
    // Inline seek bar while this audio is loaded in preview
    if (isThisActive && h_.audio) {
      double pos = h_.audio->previewPosition(), dur = h_.audio->previewDuration();
      float frac = dur > 0.001 ? static_cast<float>(std::clamp(pos / dur, 0.0, 1.0)) : 0.0f;
      std::wstring timeStr = FormatMediaTime(pos) + L" / " + FormatMediaTime(dur);
      float timeW = g.measure(timeStr, {11.5f, DWRITE_FONT_WEIGHT_NORMAL, true}) + 6;
      RectF bar{tx0, r.bottom() - 18, std::max(80.0f, r.right() - tx0 - timeW - 44), 6};
      g.fillRound(bar, 3, theme::paper);
      if (frac > 0) g.fillRound({bar.x, bar.y, std::max(6.0f, bar.w * frac), bar.h}, 3, theme::accent);
      g.fillCircle(bar.x + bar.w * frac, bar.y + 3, 5, theme::ink);
      RectF seekHit{bar.x, bar.y - 7, bar.w, 20};
      addHit(seekHit, [this, bar, dur] {
        if (!h_.audio || dur <= 0) return;
        float t = std::clamp((mouseX_ - bar.x) / std::max(1.0f, bar.w), 0.0f, 1.0f);
        h_.audio->seekPreview(t * dur);
      });
      g.text(timeStr, {bar.right() + 8, r.bottom() - 24, timeW, 18}, {11.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
      RectF stopBtn{r.right() - 32, r.bottom() - 24, 20, 18};
      DrawGlyph(g, Glyph::Close, stopBtn.x + 10, stopBtn.y + 9, 11, stopBtn.contains(mouseX_, mouseY_) ? theme::ink : theme::muted);
      addHit(stopBtn, [this] {
        if (h_.audio) h_.audio->stopPreview();
      });
    }
    if (HasNonEnglishName(path)) {
      g.strokeRound({r.x + 1, r.y + 1, r.w - 2, r.h - 2}, theme::radiusCard, theme::rose, 2);
      warnBadge(r.x - 8, r.y - 8, 20);
      if (r.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_)) {
        tipShown_ = true;
        tipRect_ = {r.x + 56, r.bottom() + 4, 384, 0};
      }
    }
  }
  if (!count) {
    RectF r = take(96);
    DrawGlyph(g, Glyph::Volume, r.x + r.w / 2, r.y + 34, 24, theme::faint);
    g.text(tx("조건에 맞는 오디오가 없습니다."), {r.x, r.y + 54, r.w, 22}, {13.5f}, theme::muted, TextAlign::Center);
  }
  endScroll(main);
}

void AssetView::paintVideo(const RectF& area) {
  Gfx& g = *gfx_;
  beginScroll(area);
  {
    std::wstring ul = tx("비디오 업로드");
    float bw = g.measure(ul, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 52;
    RectF in = panel(44 + 32);
    g.text(tx("비디오 컷신 (.webm 권장)"), {in.x, in.y, in.w - bw - 16, 22}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(tx("노드 에디터의 [비디오 컷신] 노드에서 재생할 오프닝/이벤트 영상을 등록합니다."), {in.x, in.y + 24, in.w - bw - 16, 20}, {12.5f}, theme::muted);
    button({in.right() - bw, in.y + 5, bw, kInputH}, ul, Btn::Primary, true, [this] {
      auto files = PickFiles(h_.owner, tx("비디오 업로드"), tx("비디오"), kVideoPatterns, false);
      if (files.empty()) return;
      std::string rel;
      if (!importFile("video", files[0], rel)) return;
      std::wstring base = BaseNameNoExt(files[0]);
      Json v = Json::Object();
      v.set("id", Json::String(NewId("vid_")));
      v.set("name", Json::String(N(base)));
      v.set("folder", Json::String(N(tx("컷신"))));
      v.set("filePath", Json::String(rel));
      array("videos").push(v);
      touched();
      if (h_.toast) h_.toast(tx("비디오 '{0}' 등록 완료", {base}));
    }, Glyph::Upload, true, 14);
  }
  const Json& videos = project()["videos"];
  std::vector<std::string> paths;
  for (const Json& v : videos.items()) paths.push_back(v["filePath"].str());
  fileBar(paths);
  int cols = GridColumns(bounds_.w, 1, 1, 2, 3);
  const float cg = 16;
  float cw = (col_.w - (cols - 1) * cg) / cols, ih = cw * 9 / 16, ch = ih + 52;
  int rows = static_cast<int>((videos.size() + cols - 1) / cols);
  RectF grid = take(rows * ch + std::max(0, rows - 1) * cg);
  gap(kGap);
  for (size_t i = 0; i < videos.size(); ++i) {
    const Json& v = videos[i];
    RectF c{grid.x + (i % cols) * (cw + cg), grid.y + (i / cols) * (ch + cg), cw, ch};
    if (c.bottom() < clip_.y || c.y > clip_.bottom()) continue;
    std::string path = v["filePath"].str(), id = v["id"].str();
    std::wstring absPath = h_.doc->assetPath(path);
    bool sel = selPath_ == path;
    bool playingHere = activeVideoId_ == id && videoPlayer_.isOpen();
    g.fillRound(c, theme::radiusCard, theme::paper2);
    RectF img{c.x + 1, c.y + 1, c.w - 2, ih};
    g.fillRound(img, 11, 0xFF000000);
    g.fillRect({img.x, img.y + 16, img.w, img.h - 16}, 0xFF000000);
    if (playingHere) {
      g.pushClip(img);
      videoPlayer_.draw(g, img, false);
      if (!videoPlayer_.error().empty()) {
        g.textBlock(videoPlayer_.error(), {img.x + 12, img.y + img.h / 2 - 20, img.w - 24, 48}, {12.0f}, theme::rose, 16, 3);
      }
      // Bottom playback overlay bar
      RectF ctrl{img.x, img.bottom() - 34, img.w, 34};
      g.fillRect(ctrl, 0xB8090B0E);
      RectF pb{ctrl.x + 8, ctrl.y + 5, 24, 24};
      if (videoPlayer_.isPlaying()) DrawPauseBars(g, pb.x + 12, pb.y + 12, 12, theme::ink);
      else DrawGlyph(g, Glyph::Play, pb.x + 13, pb.y + 12, 12, theme::accent);
      double vpos = videoPlayer_.position(), vdur = videoPlayer_.duration();
      float vfrac = vdur > 0.001 ? static_cast<float>(std::clamp(vpos / vdur, 0.0, 1.0)) : 0.0f;
      std::wstring tstr = FormatMediaTime(vpos) + L" / " + FormatMediaTime(vdur);
      float tw = g.measure(tstr, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}) + 6;
      RectF vbar{pb.right() + 8, ctrl.y + 14, std::max(40.0f, ctrl.right() - pb.right() - tw - 44), 6};
      g.fillRound(vbar, 3, 0x66FFFFFF);
      if (vfrac > 0) g.fillRound({vbar.x, vbar.y, std::max(4.0f, vbar.w * vfrac), vbar.h}, 3, theme::accent);
      g.text(tstr, {vbar.right() + 6, ctrl.y + 8, tw, 18}, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink2);
      RectF stp{ctrl.right() - 28, ctrl.y + 5, 22, 24};
      DrawGlyph(g, Glyph::Close, stp.x + 11, stp.y + 12, 11, theme::muted);
      g.popClip();
      addHit(pb, [this] { videoPlayer_.toggle(); });
      addHit({vbar.x, ctrl.y, vbar.w, ctrl.h}, [this, vbar, vdur] {
        if (vdur <= 0) return;
        float t = std::clamp((mouseX_ - vbar.x) / std::max(1.0f, vbar.w), 0.0f, 1.0f);
        videoPlayer_.seek(t * vdur);
      });
      addHit(stp, [this] {
        videoPlayer_.stop();
        activeVideoId_.clear();
      });
    } else {
      DrawGlyph(g, Glyph::Film, img.x + img.w / 2, img.y + img.h / 2 - 8, 28, theme::faint);
      // Play badge button in center
      bool ihv = img.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
      RectF pbtn{img.x + img.w / 2 - 22, img.y + img.h / 2 - 22, 44, 44};
      g.fillCircle(pbtn.x + 22, pbtn.y + 22, 22, ihv ? theme::accent : 0xCC181C23);
      g.strokeCircle(pbtn.x + 22, pbtn.y + 22, 21.5f, ihv ? theme::accentHi : theme::ruleStrong);
      DrawGlyph(g, Glyph::Play, pbtn.x + 23, pbtn.y + 22, 16, ihv ? theme::accentInk : theme::ink);
      addHit(img, [this, id, path, absPath] {
        selPath_ = path;
        renameDraft_ = FileStemOf(path);
        if (h_.audio) h_.audio->stopPreview();
        activeVideoId_ = id;
        videoPlayer_.open(absPath, h_.audio, false, true, false);
      });
    }
    g.text(W(v["name"].str()), {c.x + 12, img.bottom(), c.w - 60, 50}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.strokeRound({c.x + 0.5f, c.y + 0.5f, c.w - 1, c.h - 1}, theme::radiusCard, (sel || playingHere) ? theme::accent : theme::rule, (sel || playingHere) ? 2.0f : 1.0f);
    addHit({c.x, img.bottom(), c.w - 50, 50}, [this, path] {
      selPath_ = path;
      renameDraft_ = FileStemOf(path);
    });
    RectF del{c.right() - 44, img.bottom() + 12, 32, 26};
    bool hv = del.contains(mouseX_, mouseY_);
    g.fillRound(del, theme::radiusInner, hv ? theme::paper4 : theme::paper3);
    g.strokeRound({del.x + 0.5f, del.y + 0.5f, del.w - 1, del.h - 1}, theme::radiusInner, hv ? theme::ruleStrong : theme::rule);
    DrawGlyph(g, Glyph::Trash, del.x + 16, del.y + 13, 14, theme::rose);
    addHit(del, [this, id] {
      if (activeVideoId_ == id) {
        videoPlayer_.stop();
        activeVideoId_.clear();
      }
      removeById("videos", id, false);
    });
    warnFrame(c, {c.x + 8, c.y + 8, 20, 20}, path, c.y + 40);
  }
  endScroll(area);
}

// ---------------------------------------------------------------------------------------------------
// Input

bool AssetView::mouseDown(float x, float y) {
  if (!bounds_.contains(x, y)) return false;
  formMouseDown(x, y);
  return true;
}

bool AssetView::wheel(float x, float y, float delta) {
  if (!bounds_.contains(x, y)) return false;
  bool inList = (sub_ == Characters) && x < bounds_.x + 256 && y > bounds_.y + kTabsH + 53;
  if (inList) listScroll_ = std::max(0.0f, listScroll_ - delta * 0.8f);
  else scroll_[sub_] = std::max(0.0f, scroll_[sub_] - delta * 0.8f);
  return true;
}
