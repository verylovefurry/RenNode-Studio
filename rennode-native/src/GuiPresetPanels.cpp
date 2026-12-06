#include <algorithm>
#include <cmath>
#include <set>

#include "AnimatedImages.h"
#include "App.h"
#include "AssetFiles.h"
#include "FontOverrides.h"
#include "GuiPresetView.h"
#include "ProjectDefaults.h"
#include "RenpyCompiler.h"
#include "Theme.h"
#include "Utf.h"

// Side panels of the GUI preset editor: alignment, the asset list, the selected element, per-screen
// settings, project fonts and the preset itself (GuiPresetStudioView.tsx, right aside).

namespace {
constexpr float kTabH = 44, kBodyPad = 16, kInput = 34, kSmallInput = 30;

double Round4(double v) { return std::round(v * 10000) / 10000; }
std::wstring Ws(const Json& j) { return Widen(j.str()); }
bool Truthy(const Json& j) { return j.isString() ? !j.str().empty() : j.type() == Json::Type::Bool ? j.asBool() : !j.isNull(); }

// Object member for editing, created when missing.
Json& Obj(Json& parent, std::string_view key) {
  Json* j = parent.find(key);
  if (j && j->isObject()) return *j;
  return parent.set(key, Json::Object());
}

void SetBox(Json& target, const std::optional<GuiBox>& size) {
  if (!size) return;
  if (size->w) target.set("w", Json::Number(*size->w));
  if (size->h) target.set("h", Json::Number(*size->h));
}

const char* const kButtonActions[][2] = {
    {"start", "게임 시작"},          {"load", "불러오기 화면"},     {"save", "저장 화면"},      {"preferences", "설정 화면"},
    {"history", "기록"},             {"main_menu", "타이틀로"},     {"quit", "게임 종료"},      {"return", "돌아가기"},
    {"rollback", "되감기"},          {"skip", "넘기기"},            {"auto", "자동 진행"},      {"jump", "라벨로 이동"},
    {"show_screen", "플러그인 화면 열기"}, {"url", "웹 페이지 열기"},
};

const char* const kSharedMenuKeys[] = {"background", "useOverlay", "overlay", "showTitle", "titlePos", "titleSize",
                                       "titleColor", "titleFont", "content",  "buttons",   "buttonStyle", "layers"};
}  // namespace

// ---------------------------------------------------------------------------------------------------
// Data helpers

void GuiPresetView::patchLayer(const std::string& lid, const std::function<void(Json&)>& fn) {
  update([&](Json& p) {
    if (Json* list = LayersFor(p, screen_))
      for (Json& l : list->items())
        if (l["id"].str() == lid) fn(l);
  });
}

void GuiPresetView::updateButton(const std::string& bid, const std::function<void(Json&)>& fn) {
  update([&](Json& p) {
    if (Json* list = ButtonsFor(p, screen_))
      for (Json& b : list->items())
        if (b["id"].str() == bid) fn(b);
  });
}

void GuiPresetView::setGm(const std::function<void(Json&)>& fn) {
  update([&](Json& p) { fn(Obj(Obj(p, "gameMenus"), screen_)); });
}

void GuiPresetView::setSlots(const std::function<void(Json&)>& fn) {
  setGm([&](Json& gm) {
    Json* s = gm.find("slots");
    if (!s || !s->isObject()) s = &gm.set("slots", CreateDefaultFileSlots());
    fn(*s);
  });
}

// Slot size and part positions that fit the content area for a layout (a grid fills it, list rows are wide).
void GuiPresetView::fitSlots(Json& gm, const std::string& layout) {
  Json* fsp = gm.find("slots");
  if (!fsp || !fsp->isObject()) fsp = &gm.set("slots", CreateDefaultFileSlots());
  Json& fs = *fsp;
  const Json& content = gm["content"];
  double cw = content["w"].asNumber(0.7) * W(), ch = content["h"].asNumber(0.7) * H();
  double sp = fs["spacing"].asNumber();
  fs.set("layout", Json::String(layout));
  if (layout == "list") {
    double w = std::max(200.0, std::min(cw - 40, 900.0));
    fs.set("slotW", Json::Number(Round4(w / W())));
    fs.set("slotH", Json::Number(Round4(110 / H())));
    fs.set("thumb", BoxJson({0.02, 0.08, Round4(150 / w), 0.84}));
    fs.set("timeBox", BoxJson({Round4(170 / w), 0.22, std::nullopt, std::nullopt}));
    fs.set("nameBox", BoxJson({Round4(170 / w), 0.56, std::nullopt, std::nullopt}));
    return;
  }
  int cols = layout == "grid4x3" ? 4 : 3, rows = layout == "grid4x3" ? 3 : 2;
  double w = std::floor((cw * 0.96 - (cols - 1) * sp) / cols);
  double h = std::floor((ch - 60 - 50 - (rows - 1) * sp) / rows);
  Json d = CreateDefaultFileSlots();
  fs.set("slotW", Json::Number(Round4(std::max(40.0, w) / W())));
  fs.set("slotH", Json::Number(Round4(std::max(40.0, h) / H())));
  fs.set("thumb", d["thumb"]);
  fs.set("timeBox", d["timeBox"]);
  fs.set("nameBox", d["nameBox"]);
}

// ---------------------------------------------------------------------------------------------------
// Building blocks

RectF GuiPresetView::sectionHead(const std::wstring& title, const std::wstring& aside) {
  Gfx& g = *gfx_;
  if (!firstSection_) {
    g.line(col_.x, y_ + 0.5f, col_.right(), y_ + 0.5f, theme::rule);
    y_ += 16;
  }
  firstSection_ = false;
  RectF row = take(26);
  g.text(title, {row.x, row.y, row.w, row.h}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  if (!aside.empty()) g.text(aside, row, {12.5f}, theme::faint, TextAlign::Trailing);
  y_ += 10;
  return row;
}

RectF GuiPresetView::labelled(const std::wstring& text, float h) {
  Gfx& g = *gfx_;
  RectF l = take(18);
  g.text(text, l, {13.0f}, theme::muted);
  y_ += 4;
  RectF c = take(h);
  y_ += 10;
  return c;
}

void GuiPresetView::toolButton(const RectF& box, Glyph glyph, bool enabled, std::function<void()> act) {
  Gfx& g = *gfx_;
  bool hover = enabled && box.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
  if (enabled) {
    g.fillRound(box, theme::radiusInner, hover ? theme::paper4 : theme::paper3);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, hover ? theme::ruleStrong : theme::rule);
  } else {
    g.pushOpacity(0.4f);
    g.fillRound(box, theme::radiusInner, theme::paper3);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::rule);
  }
  DrawGlyph(g, glyph, box.x + box.w / 2, box.y + box.h / 2, 14, hover ? theme::ink : theme::ink2);
  if (!enabled) g.popOpacity();
  else addHit(box, std::move(act));
}

void GuiPresetView::colorBox(const RectF& box, const std::string& value, std::function<void(const std::string&)> onChange) {
  Gfx& g = *gfx_;
  bool hover = box.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
  drawFrame(box, false, hover);
  std::string hex = value.size() >= 7 ? value.substr(0, 7) : (value.empty() ? "#000000" : value);
  RectF sw{box.x + 8, box.y + (box.h - 18) / 2, 18, 18};
  g.fillRound(sw, 4, CssColor(hex, 0xFF000000));
  g.strokeRound({sw.x + 0.5f, sw.y + 0.5f, sw.w - 1, sw.h - 1}, 4, theme::ruleStrong);
  g.text(Widen(hex), {sw.right() + 8, box.y, box.w - 42, box.h}, {13.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink);
  HWND owner = h_.owner;
  addHit(box, [owner, hex, onChange] {
    std::string out;
    if (PickColor(owner, hex, out)) onChange(out);
  });
}

void GuiPresetView::imageRow(const std::wstring& text, const std::string& path, std::function<void()> onPick, std::function<void()> onClear) {
  Gfx& g = *gfx_;
  RectF r = take(52);
  y_ += 10;
  g.fillRound(r, theme::radiusInner, theme::paper);
  g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, theme::rule);
  RectF th{r.x + 8, r.y + 8, 56, 36};
  g.fillRound(th, 4, theme::paper3);
  if (!path.empty()) {
    if (ID2D1Bitmap* bmp = g.image(h_.doc->assetPath(ActiveAnimationFramePath(project(), path, AnimNowSec())), 160)) {
      g.pushClip(th);
      g.drawImage(bmp, th, false);
      g.popClip();
    }
  } else {
    g.text(tx("없음"), th, {12.0f}, theme::faint, TextAlign::Center);
  }
  bool clearable = onClear && !path.empty();
  std::wstring btn = path.empty() ? tx("선택") : tx("교체");
  float bw = g.measure(btn, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 18;
  float right = r.right() - 8 - (clearable ? 28 : 0);
  RectF b{right - bw, r.y + 13, bw, 26};
  g.text(text, {th.right() + 10, r.y, b.x - th.right() - 18, r.h}, {13.5f}, theme::ink);
  button(b, btn, Btn::Ghost, false, std::move(onPick), Glyph::File, false, 13.0f);
  if (clearable) iconButton({r.right() - 8 - 24, r.y + 14, 24, 24}, Glyph::Close, theme::rose, true, std::move(onClear));
}

void GuiPresetView::fontSelect(const RectF& box, const std::string& value, const std::wstring& inherit, std::function<void(const std::string&)> onChange) {
  std::vector<std::pair<std::string, std::wstring>> opts = {
      {"", inherit},
      {"builtin:korean", tx("한글 기본 (SourceHanSansLite, SDK 제공)")},
      {"builtin:dejavu", tx("Ren'Py 기본 (DejaVuSans, 한글 미지원)")},
  };
  for (const Json& f : project()["fonts"].items()) opts.push_back({f["id"].str(), Ws(f["name"])});
  std::vector<PopupItem> items;
  std::wstring display = inherit;
  bool found = false;
  for (const auto& o : opts) {
    bool sel = o.first == value;
    if (sel) {
      display = o.second;
      found = true;
    }
    items.push_back({o.second, L"", sel, false});
  }
  if (!found && !value.empty()) display = Widen(value);
  int pickIdx = -1;
  if (h_.pickSystemFont) {
    pickIdx = static_cast<int>(items.size());
    items.push_back({tx("+ 설치된 시스템 폰트에서 찾기..."), L"", false, false});
  }
  Form::select(box, items, display, [this, opts, pickIdx, onChange](int i) {
    if (pickIdx >= 0 && i == pickIdx && h_.pickSystemFont) {
      h_.pickSystemFont(tx("시스템 폰트 선택"), [onChange](const std::string& fid) {
        if (!fid.empty()) onChange(fid);
      });
      return;
    }
    if (i >= 0 && i < static_cast<int>(opts.size())) onChange(opts[static_cast<size_t>(i)].first);
  });
}

void GuiPresetView::segmented(const std::wstring& text, const std::vector<std::pair<std::string, std::wstring>>& options, const std::string& value,
                              std::function<void(const std::string&)> onChange) {
  Gfx& g = *gfx_;
  RectF l = take(18);
  g.text(text, l, {13.0f}, theme::muted);
  y_ += 4;
  RectF r = take(34);
  y_ += 10;
  g.fillRound(r, theme::radiusInner, theme::paper);
  g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, theme::rule);
  auto cells = split({r.x + 3, r.y + 3, r.w - 6, r.h - 6}, static_cast<int>(options.size()), 2);
  for (size_t i = 0; i < options.size(); ++i) {
    bool on = options[i].first == value;
    bool hover = cells[i].contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
    if (on) g.fillRound(cells[i], 6, theme::accentSoft);
    else if (hover) g.fillRound(cells[i], 6, theme::paper3);
    g.text(options[i].second, cells[i], {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}, on || hover ? theme::ink : theme::muted, TextAlign::Center);
    std::string v = options[i].first;
    if (!on) addHit(cells[i], [onChange, v] { onChange(v); });
  }
}

void GuiPresetView::positionFields(const GuiBox& box, const std::string& id) {
  Gfx& g = *gfx_;
  std::vector<std::pair<char, std::wstring>> keys = {{'x', L"X (px)"}, {'y', L"Y (px)"}};
  if (box.w) keys.push_back({'w', tx("너비") + L" (px)"});
  if (box.h) keys.push_back({'h', tx("높이") + L" (px)"});
  for (size_t i = 0; i < keys.size(); i += 2) {
    RectF row = take(18 + 4 + kSmallInput);
    y_ += 8;
    auto cols = split(row, 2);
    for (size_t j = 0; j < 2 && i + j < keys.size(); ++j) {
      char k = keys[i + j].first;
      g.text(keys[i + j].second, {cols[j].x, cols[j].y, cols[j].w, 18}, {12.0f}, theme::muted);
      double size = (k == 'x' || k == 'w') ? W() : H();
      double v = k == 'x' ? box.x : k == 'y' ? box.y : k == 'w' ? box.w.value_or(0) : box.h.value_or(0);
      numberInput("gui:pos:" + id + ":" + k, {cols[j].x, cols[j].y + 22, cols[j].w, kSmallInput}, std::round(v * size), [this, id, k, size](double nv) {
        update([&](Json& p) {
          std::optional<GuiBox> cur;
          for (const GuiElement& e : ElementsOf(p, screen_))
            if (e.id == id) cur = e.box;
          if (!cur) return;
          GuiBox b = *cur;
          double f = nv / size;
          if (k == 'x') b.x = f;
          else if (k == 'y') b.y = f;
          else if (k == 'w') b.w = f;
          else b.h = f;
          ApplyBox(p, screen_, id, b);
        });
      });
    }
  }
  y_ += 2;
}

void GuiPresetView::ghostButton(const std::wstring& text, Glyph glyph, std::function<void()> act, uint32_t color) {
  Gfx& g = *gfx_;
  RectF b = take(kInput);
  y_ += 10;
  bool hover = b.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
  g.fillRound(b, theme::radiusInner, hover ? theme::paper4 : theme::paper3);
  g.strokeRound({b.x + 0.5f, b.y + 0.5f, b.w - 1, b.h - 1}, theme::radiusInner, hover ? theme::ruleStrong : theme::rule);
  uint32_t fg = color ? color : hover ? theme::ink : theme::ink2;
  TextStyle st{13.5f, DWRITE_FONT_WEIGHT_MEDIUM};
  float tw = g.measure(text, st), total = 14 + 6 + tw, x = b.x + (b.w - total) / 2;
  DrawGlyph(g, glyph, x + 7, b.y + b.h / 2, 14, fg);
  g.text(text, {x + 20, b.y, tw + 4, b.h}, st, fg);
  addHit(b, std::move(act));
}

void GuiPresetView::naturalButton(const std::string& path, std::function<void(double, double)> apply) {
  if (path.empty()) return;
  ghostButton(tx("이미지 원래 크기로"), Glyph::Scan, [this, path, apply] {
    if (auto s = naturalOf(path)) apply(s->first, s->second);
    else if (h_.toast) h_.toast(tx("이미지 크기를 읽지 못했습니다."));
  });
}

void GuiPresetView::buttonStyleFields(const std::string& keyBase, const std::string& color, const std::string& hover, double size,
                                      std::function<void(const std::string&, const std::string&, double)> onChange) {
  Gfx& g = *gfx_;
  RectF row = take(18 + 4 + kSmallInput);
  y_ += 10;
  auto cols = split(row, 3);
  const std::wstring labels[3] = {tx("글자 크기"), tx("기본색"), tx("호버색")};
  for (int i = 0; i < 3; ++i) g.text(labels[i], {cols[i].x, cols[i].y, cols[i].w, 18}, {13.0f}, theme::muted);
  numberInput(keyBase + ":size", {cols[0].x, cols[0].y + 22, cols[0].w, kSmallInput}, size,
              [color, hover, onChange](double v) { onChange(color, hover, v); });
  colorBox({cols[1].x, cols[1].y + 22, cols[1].w, kSmallInput}, color, [hover, size, onChange](const std::string& c) { onChange(c, hover, size); });
  colorBox({cols[2].x, cols[2].y + 22, cols[2].w, kSmallInput}, hover, [color, size, onChange](const std::string& c) { onChange(color, c, size); });
}

// ---------------------------------------------------------------------------------------------------
// Side panel

void GuiPresetView::paintSide(const RectF& r) {
  Gfx& g = *gfx_;
  clip_ = r;
  g.fillRect(r, theme::paper2);
  g.line(r.x + 0.5f, r.y, r.x + 0.5f, r.bottom(), theme::rule);
  // tabs
  RectF bar{r.x + 1, r.y, r.w - 1, kTabH};
  g.line(bar.x, bar.bottom() - 0.5f, bar.right(), bar.bottom() - 0.5f, theme::rule);
  const std::pair<Side, std::wstring> tabs[] = {{Side::Layout, tx("배치")}, {Side::Fonts, tx("폰트")}, {Side::Preset, tx("프리셋")}};
  float x = bar.x + 8;
  TextStyle ts{13.0f, DWRITE_FONT_WEIGHT_MEDIUM};
  for (const auto& t : tabs) {
    float w = g.measure(t.second, ts) + 24;
    RectF tr{x, bar.y, w, bar.h};
    bool active = side_ == t.first, hover = tr.contains(mouseX_, mouseY_);
    g.text(t.second, tr, ts, active ? theme::ink : hover ? theme::ink2 : theme::muted, TextAlign::Center);
    if (active) g.fillRect({tr.x + 6, tr.bottom() - 2, tr.w - 12, 2}, theme::accent);
    Side s = t.first;
    addHit(tr, [this, s] { side_ = s; });
    x += w;
  }
  // body
  sideBody_ = {r.x + 1, bar.bottom(), r.w - 1, r.bottom() - bar.bottom()};
  float& scroll = sideScroll_[static_cast<int>(side_)];
  scroll = std::clamp(scroll, 0.0f, std::max(0.0f, sideContentH_ - sideBody_.h));
  clip_ = sideBody_;
  g.pushClip(sideBody_);
  col_ = {sideBody_.x + kBodyPad, 0, sideBody_.w - kBodyPad * 2 - 4, 0};
  y_ = sideBody_.y + kBodyPad - scroll;
  float top = y_;
  firstSection_ = true;
  if (side_ == Side::Layout) {
    paintArrange();
    paintAssets();
    paintSelected();
    paintScreenSettings();
    ghostButton(tx("이 화면 배치 초기화"), Glyph::RotateCcw, [this] { resetScreen(); });
  } else if (side_ == Side::Fonts) {
    paintFontsTab();
  } else {
    paintPresetTab();
  }
  sideContentH_ = y_ - top + kBodyPad;
  // scrollbar
  if (sideContentH_ > sideBody_.h + 0.5f) {
    float th = sideBody_.h * sideBody_.h / sideContentH_;
    float ty = sideBody_.y + (sideBody_.h - th) * scroll / (sideContentH_ - sideBody_.h);
    g.fillRound({sideBody_.right() - 7, ty, 4, th}, 2, theme::ruleStrong);
  }
  g.popClip();
  clip_ = bounds_;
}

void GuiPresetView::paintArrange() {
  Gfx& g = *gfx_;
  std::vector<std::string> live = liveSel();
  size_t alignable = std::count_if(live.begin(), live.end(), [](const std::string& id) { return !IsSlotPart(id); });
  bool multi = alignable > 1;
  bool canAlign = multi || (!live.empty() && !IsSlotPart(live.back()));
  sectionHead(tx("정렬과 분포"), live.size() > 1 ? tx("{0}개 선택", {std::to_wstring(live.size())}) : L"");
  auto smallLabel = [&](const std::wstring& s) {
    RectF l = take(17);
    g.text(s, l, {12.5f}, theme::muted);
    y_ += 4;
  };
  smallLabel(tx("정렬"));
  {
    RectF row = take(30);
    y_ += 8;
    auto cells = split(row, 6, 4);
    const std::pair<Align, Glyph> btns[] = {{Align::Left, Glyph::AlignRight},  {Align::HCenter, Glyph::AlignCenterX}, {Align::Right, Glyph::AlignLeft},
                                            {Align::Top, Glyph::AlignBottom},   {Align::VCenter, Glyph::AlignMiddleY},  {Align::Bottom, Glyph::AlignTop}};
    for (int i = 0; i < 6; ++i) {
      Align m = btns[i].first;
      toolButton(cells[static_cast<size_t>(i)], btns[i].second, canAlign, [this, m] { align(m); });
    }
  }
  smallLabel(tx("분포"));
  {
    RectF row = take(30);
    y_ += 8;
    auto cells = split(row, 6, 4);
    const struct {
      char axis;
      int ref;
      Glyph glyph;
    } btns[] = {{'y', 0, Glyph::DistTop}, {'y', 1, Glyph::DistCenterY}, {'y', 2, Glyph::DistBottom},
                {'x', 0, Glyph::DistLeft}, {'x', 1, Glyph::DistCenterX}, {'x', 2, Glyph::DistRight}};
    for (int i = 0; i < 6; ++i) {
      char axis = btns[i].axis;
      int ref = btns[i].ref;
      toolButton(cells[static_cast<size_t>(i)], btns[i].glyph, multi, [this, axis, ref] { distribute(axis, ref); });
    }
  }
  smallLabel(tx("등간격 분포"));
  {
    RectF row = take(30);
    y_ += 8;
    auto cells = split(row, 2, 4);
    toolButton(cells[0], Glyph::SpaceY, multi, [this] { spaceEvenly('y'); });
    toolButton(cells[1], Glyph::SpaceX, multi, [this] { spaceEvenly('x'); });
  }
  // what the buttons line up with
  Json* p = preset();
  const Json* gx = nullptr;
  const Json* gy = nullptr;
  int countX = 0, countY = 0;
  for (const Json& gd : GuidesOf(*p, screen_).items()) {
    bool vertical = gd["axis"].str() == "x";
    (vertical ? countX : countY)++;
    if (vertical && gd["id"].str() == refX_) gx = &gd;
    if (!vertical && gd["id"].str() == refY_) gy = &gd;
  }
  auto refLabel = [&](const Json* gd, bool vertical) {
    return (vertical ? tx("세로") : tx("가로")) + L" " +
           (gd ? std::to_wstring(static_cast<long long>(std::llround((*gd)["pos"].asNumber() * (vertical ? W() : H())))) + L"px" : tx("중앙"));
  };
  auto rangeText = [&](int n) { return n >= 2 ? tx("가이드 사이") : tx("게임 화면"); };
  TextStyle st{12.0f};
  std::wstring t1 = tx("정렬 기준"), t2 = tx("분포 범위");
  float lw = std::max(g.measure(t1, st), g.measure(t2, st)) + 8;
  RectF l1 = take(17);
  g.text(t1, l1, st, theme::faint);
  g.text(multi ? tx("선택한 에셋끼리") : refLabel(gx, true) + L", " + refLabel(gy, false), {l1.x + lw, l1.y, l1.w - lw, l1.h}, st, theme::muted);
  RectF l2 = take(17);
  g.text(t2, l2, st, theme::faint);
  g.text(tx("가로 {0} · 세로 {1}", {rangeText(countX), rangeText(countY)}), {l2.x + lw, l2.y, l2.w - lw, l2.h}, st, theme::muted);
  y_ += 16;
}

void GuiPresetView::paintAssets() {
  Gfx& g = *gfx_;
  std::vector<GuiElement> els = elements();
  RectF head = sectionHead(tx("GUI 에셋 ({0})", {std::to_wstring(els.size())}));
  // "에셋 추가" menu at the right of the title
  std::wstring addLabel = tx("에셋 추가");
  TextStyle bs{13.0f, DWRITE_FONT_WEIGHT_MEDIUM};
  float aw = g.measure(addLabel, bs) + 46;
  RectF ab{head.right() - aw, head.y, aw, 26};
  bool hover = ab.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
  g.fillRound(ab, theme::radiusInner, hover ? theme::paper4 : theme::paper3);
  g.strokeRound({ab.x + 0.5f, ab.y + 0.5f, ab.w - 1, ab.h - 1}, theme::radiusInner, hover ? theme::ruleStrong : theme::rule);
  DrawGlyph(g, Glyph::Plus, ab.x + 14, ab.y + 13, 12, theme::ink2);
  g.text(addLabel, {ab.x + 24, ab.y, aw - 40, ab.h}, bs, hover ? theme::ink : theme::ink2);
  DrawGlyph(g, Glyph::ChevronDown, ab.right() - 12, ab.y + 13, 10, theme::muted);
  addHit(ab, [this, ab] {
    bool hasPlugins = !PluginScreens(project()).empty();
    std::vector<PopupItem> items = {
        {tx("텍스트"), tx("문구를 직접 배치")},
        {tx("버튼"), tx("누르면 동작하는 버튼")},
        {tx("이미지"), tx("원본 크기로 배치")},
        {tx("플러그인"), hasPlugins ? tx("플러그인 화면을 끼워 넣기") : tx("screen을 정의한 플러그인 없음")},
    };
    popup_->open(ab, items, [this, hasPlugins](int i) {
      static const char* const kinds[] = {"text", "button", "image", "plugin"};
      if (i < 0 || i > 3 || (i == 3 && !hasPlugins)) return;
      addAsset(kinds[i]);
    }, 224);
  });
  // list
  std::vector<std::string> live = liveSel();
  for (const GuiElement& el : els) {
    RectF row = take(30);
    y_ += 2;
    bool active = std::find(live.begin(), live.end(), el.id) != live.end();
    bool rowHover = row.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
    if (active) g.fillRound(row, 6, theme::accentSoft);
    else if (rowHover) g.fillRound(row, 6, theme::paper3);
    float right = row.right() - 4;
    if (CanToggle(el)) {
      RectF eye{right - 24, row.y + 3, 24, 24};
      std::string id = el.id;
      bool vis = el.visible > 0;
      iconButton(eye, vis ? Glyph::Eye : Glyph::EyeOff, vis ? theme::ink2 : theme::faint, true,
                 [this, id, vis] { update([&](Json& p) { ApplyVisible(p, screen_, id, !vis); }, true); });
      right = eye.x - 4;
    }
    std::wstring kind = KindLabel(el.kind);
    TextStyle ks{12.5f};
    float kw = g.measure(kind, ks) + 2;
    g.text(kind, {right - kw, row.y, kw, row.h}, ks, el.custom ? theme::accent : theme::faint);
    g.text(el.label, {row.x + 8, row.y, right - kw - row.x - 16, row.h}, {13.0f}, el.visible == 0 ? theme::faint : theme::ink);
    std::string id = el.id;
    addHit({row.x, row.y, right - row.x, row.h}, [this, id] {
      bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
      select(id, ctrl);
    });
  }
  y_ += 14;
}

void GuiPresetView::paintSelected() {
  Gfx& g = *gfx_;
  Json* pp = preset();
  std::vector<std::string> live = liveSel();
  if (!pp || live.empty()) return;
  const Json& p = *pp;
  std::optional<GuiElement> sel;
  for (const GuiElement& e : elements())
    if (e.id == live.back()) sel = e;
  if (!sel) return;
  const std::string id = sel->id;
  bool isBuiltinButton = id.rfind("btn:", 0) == 0;
  const Json* layer = nullptr;
  if (id.rfind("layer:", 0) == 0)
    for (const Json& l : LayersOf(p, screen_).items())
      if ("layer:" + l["id"].str() == id) layer = &l;
  const Json* btn = nullptr;
  if (isBuiltinButton)
    for (const Json& b : ButtonsOf(p, screen_).items())
      if ("btn:" + b["id"].str() == id) btn = &b;
  bool slotPart = IsSlotPart(id);

  sectionHead(tx("선택: {0}", {sel->label}), KindLabel(sel->kind));
  if (CanToggle(*sel)) {
    RectF row = take(26);
    y_ += 8;
    bool vis = sel->visible > 0;
    checkbox(row, tx("화면에 표시"), vis, [this, id](bool v) { update([&](Json& pr) { ApplyVisible(pr, screen_, id, v); }); });
  }
  // position fields: text-sized elements only have a position
  GuiBox fieldsBox = sel->box;
  if (btn && !Truthy((*btn)["idleImage"])) fieldsBox = {sel->box.x, sel->box.y, std::nullopt, std::nullopt};
  if (layer) {
    std::string k = (*layer)["kind"].str();
    if (k == "text" || (k == "button" && !Truthy((*layer)["filePath"]))) fieldsBox = {sel->box.x, sel->box.y, std::nullopt, std::nullopt};
  }
  if (slotPart && id != "slot:thumb") fieldsBox = {sel->box.x, sel->box.y, std::nullopt, std::nullopt};
  if (slotPart) {
    std::wstring msg = tx("첫 번째 슬롯 안에서 드래그하면 모든 슬롯에 같은 위치가 적용됩니다.");
    int lines = std::max(1, g.countLines(msg, col_.w, {13.0f}, 20));
    RectF r = take(lines * 20.0f);
    g.textBlock(msg, r, {13.0f}, theme::muted, 20, lines);
    y_ += 10;
  } else {
    positionFields(fieldsBox, id);
  }

  auto fontField = [&](const std::wstring& label, const Json& value, const std::wstring& inherit, std::function<void(const std::string&)> set) {
    fontSelect(labelled(label, kInput), value.str(), inherit, std::move(set));
  };
  auto setRef = [](Json& o, const char* key, const std::string& ref) {
    if (ref.empty()) o.erase(key);
    else o.set(key, Json::String(ref));
  };
  auto numColor = [&](const std::string& keyBase, const std::wstring& numLabel, double num, const std::wstring& colorLabel, const std::string& color,
                      std::function<void(double)> setNum, std::function<void(const std::string&)> setColor) {
    RectF row = take(18 + 4 + kSmallInput);
    y_ += 10;
    auto cols = split(row, 2);
    g.text(numLabel, {cols[0].x, cols[0].y, cols[0].w, 18}, {13.0f}, theme::muted);
    g.text(colorLabel, {cols[1].x, cols[1].y, cols[1].w, 18}, {13.0f}, theme::muted);
    numberInput(keyBase, {cols[0].x, cols[0].y + 22, cols[0].w, kSmallInput}, num, std::move(setNum));
    colorBox({cols[1].x, cols[1].y + 22, cols[1].w, kSmallInput}, color, std::move(setColor));
  };
  auto setTitle = [this](std::function<void(Json&)> fn) { update([&](Json& pr) { fn(Obj(pr, "title")); }); };

  if (btn) {
    std::string bid = (*btn)["id"].str();
    textInput("gui:btn:" + bid + ":label", labelled(tx("버튼 문구"), kInput), Ws((*btn)["label"]),
              [this, bid](const std::wstring& v) { updateButton(bid, [&](Json& b) { b.set("label", Json::String(Narrow(v))); }); });
    bool hasImage = Truthy((*btn)["idleImage"]);
    if (!hasImage)
      fontField(tx("글꼴"), (*btn)["font"], tx("UI 폰트 사용"),
                [this, bid, setRef](const std::string& ref) { updateButton(bid, [&](Json& b) { setRef(b, "font", ref); }); });
    imageRow(tx("기본 이미지 (텍스트 대신)"), (*btn)["idleImage"].str(),
             [this, bid] {
               std::string rel;
               std::optional<GuiBox> nat;
               if (!pickGuiImage(rel, &nat)) return;
               updateButton(bid, [&](Json& b) {
                 b.set("idleImage", Json::String(rel));
                 SetBox(b, nat);
               });
             },
             [this, bid] {
               updateButton(bid, [&](Json& b) {
                 b.set("idleImage", Json::String(""));
                 b.set("hoverImage", Json::String(""));
               });
             });
    if (hasImage) {
      imageRow(tx("마우스를 올렸을 때 이미지"), (*btn)["hoverImage"].str(),
               [this, bid] {
                 std::string rel;
                 if (pickGuiImage(rel)) updateButton(bid, [&](Json& b) { b.set("hoverImage", Json::String(rel)); });
               },
               [this, bid] { updateButton(bid, [&](Json& b) { b.set("hoverImage", Json::String("")); }); });
      naturalButton((*btn)["idleImage"].str(), [this, bid](double w, double h) {
        updateButton(bid, [&](Json& b) {
          b.set("w", Json::Number(w));
          b.set("h", Json::Number(h));
        });
      });
    }
  } else if (layer) {
    std::string lid = (*layer)["id"].str();
    std::string kind = (*layer)["kind"].str("image");
    if (kind.empty()) kind = "image";
    textInput("gui:layer:" + lid + ":name", labelled(tx("이름 (목록 표시용)"), kInput), Ws((*layer)["name"]),
              [this, lid](const std::wstring& v) { patchLayer(lid, [&](Json& l) { l.set("name", Json::String(Narrow(v))); }); });
    auto pickInto = [this, lid] {
      std::string rel;
      std::optional<GuiBox> nat;
      if (!pickGuiImage(rel, &nat)) return;
      patchLayer(lid, [&](Json& l) {
        l.set("filePath", Json::String(rel));
        SetBox(l, nat);
      });
    };
    auto natural = [this, lid](double w, double h) {
      patchLayer(lid, [&](Json& l) {
        l.set("w", Json::Number(w));
        l.set("h", Json::Number(h));
      });
    };
    std::string filePath = (*layer)["filePath"].str();
    if (kind == "image") {
      imageRow(tx("이미지"), filePath, pickInto, nullptr);
      naturalButton(filePath, natural);
    } else if (kind == "text") {
      textArea("gui:layer:" + lid + ":text", labelled(tx("문구 (줄바꿈 가능)"), 64), Ws((*layer)["text"]),
               [this, lid](const std::wstring& v) { patchLayer(lid, [&](Json& l) { l.set("text", Json::String(Narrow(v))); }); }, false, false, 13.5f, 20);
      numColor("gui:layer:" + lid + ":size", tx("글자 크기"), (*layer)["textSize"].asNumber(24) ? (*layer)["textSize"].asNumber(24) : 24, tx("색"),
               (*layer)["color"].str("#ffffff"),
               [this, lid](double v) { patchLayer(lid, [&](Json& l) { l.set("textSize", Json::Number(v)); }); },
               [this, lid](const std::string& c) { patchLayer(lid, [&](Json& l) { l.set("color", Json::String(c)); }); });
      fontField(tx("글꼴"), (*layer)["font"], tx("UI 폰트 사용"),
                [this, lid, setRef](const std::string& ref) { patchLayer(lid, [&](Json& l) { setRef(l, "font", ref); }); });
    } else if (kind == "button") {
      std::string action = (*layer)["action"].str("start");
      if (action.empty()) action = "start";
      textInput("gui:layer:" + lid + ":text", labelled(tx("버튼 문구"), kInput), Ws((*layer)["text"]),
                [this, lid](const std::wstring& v) { patchLayer(lid, [&](Json& l) { l.set("text", Json::String(Narrow(v))); }); });
      {
        std::vector<PopupItem> items;
        std::wstring display;
        for (const auto& a : kButtonActions) {
          bool on = action == a[0];
          if (on) display = tx(a[1]);
          items.push_back({tx(a[1]), L"", on, false});
        }
        Form::select(labelled(tx("누르면"), kInput), items, display, [this, lid](int i) {
          if (i < 0 || i >= static_cast<int>(std::size(kButtonActions))) return;
          std::string v = kButtonActions[i][0];
          patchLayer(lid, [&](Json& l) {
            l.set("action", Json::String(v));
            l.set("actionArg", Json::String(""));
          });
        });
      }
      auto setArg = [this, lid](const std::wstring& v) { patchLayer(lid, [&](Json& l) { l.set("actionArg", Json::String(Narrow(v))); }); };
      std::wstring arg = Ws((*layer)["actionArg"]);
      if (action == "jump") {
        std::vector<std::string> labels;
        std::set<std::string> seen;
        for (const auto& e : ScriptEntryLabels(project()["scripts"]))
          if (!e.second.empty() && seen.insert(e.second).second) labels.push_back(e.second);
        for (const Json& n : project()["nodes"].items())
          if (n["type"].str() == "start" && !n["data"]["isEntry"].asBool()) {
            std::string ln = n["data"]["labelName"].str();
            if (!ln.empty() && seen.insert(ln).second) labels.push_back(ln);
          }
        textInput("gui:layer:" + lid + ":jump", labelled(tx("이동할 라벨"), kInput), arg, setArg, true, &labels, tx("예: chapter_story"));
      } else if (action == "show_screen") {
        std::vector<PluginScreen> plugins = PluginScreens(project());
        std::vector<PopupItem> items = {{tx("-- 화면 선택 --"), L"", arg.empty(), false}};
        std::wstring display = tx("-- 화면 선택 --");
        for (const PluginScreen& ps : plugins) {
          std::wstring lab = Widen(ps.screen) + L" (" + Widen(ps.pluginName) + L")";
          bool on = Widen(ps.screen) == arg;
          if (on) display = lab;
          items.push_back({lab, L"", on, false});
        }
        Form::select(labelled(tx("열 플러그인 화면"), kInput), items, display, [this, lid, plugins](int i) {
          std::string v = i <= 0 || i > static_cast<int>(plugins.size()) ? "" : plugins[static_cast<size_t>(i - 1)].screen;
          patchLayer(lid, [&](Json& l) { l.set("actionArg", Json::String(v)); });
        });
        if (plugins.empty()) {
          std::wstring msg = tx("screen을 정의한 플러그인이 없습니다. [변수 및 설정]에서 플러그인을 추가하세요.");
          y_ -= 6;
          int lines = std::max(1, g.countLines(msg, col_.w, {12.5f}, 18));
          g.textBlock(msg, take(lines * 18.0f), {12.5f}, theme::faint, 18, lines);
          y_ += 10;
        }
      } else if (action == "url") {
        textInput("gui:layer:" + lid + ":url", labelled(tx("웹 주소"), kInput), arg, setArg, true, nullptr, L"https://");
      }
      if (filePath.empty()) {
        double size = (*layer)["textSize"].asNumber(22);
        buttonStyleFields("gui:layer:" + lid + ":style", (*layer)["color"].str("#cccccc"), (*layer)["hoverColor"].str("#ffffff"), size ? size : 22,
                          [this, lid](const std::string& c, const std::string& hc, double s) {
                            patchLayer(lid, [&](Json& l) {
                              l.set("textSize", Json::Number(s));
                              l.set("color", Json::String(c));
                              l.set("hoverColor", Json::String(hc));
                            });
                          });
        fontField(tx("글꼴"), (*layer)["font"], tx("UI 폰트 사용"),
                  [this, lid, setRef](const std::string& ref) { patchLayer(lid, [&](Json& l) { setRef(l, "font", ref); }); });
      }
      imageRow(tx("기본 이미지 (텍스트 대신)"), filePath, pickInto, [this, lid] {
        patchLayer(lid, [&](Json& l) {
          l.set("filePath", Json::String(""));
          l.set("hoverImage", Json::String(""));
        });
      });
      if (!filePath.empty()) {
        imageRow(tx("마우스를 올렸을 때 이미지"), (*layer)["hoverImage"].str(),
                 [this, lid] {
                   std::string rel;
                   if (pickGuiImage(rel)) patchLayer(lid, [&](Json& l) { l.set("hoverImage", Json::String(rel)); });
                 },
                 [this, lid] { patchLayer(lid, [&](Json& l) { l.set("hoverImage", Json::String("")); }); });
        naturalButton(filePath, natural);
      }
    } else {
      std::vector<PluginScreen> plugins = PluginScreens(project());
      std::string cur = (*layer)["pluginScreen"].str();
      std::vector<PopupItem> items = {{tx("-- 화면 선택 --"), L"", cur.empty(), false}};
      std::wstring display = tx("-- 화면 선택 --");
      for (const PluginScreen& ps : plugins) {
        std::wstring lab = Widen(ps.screen) + L" (" + Widen(ps.pluginName) + L")";
        if (ps.screen == cur) display = lab;
        items.push_back({lab, L"", ps.screen == cur, false});
      }
      Form::select(labelled(tx("표시할 플러그인 화면"), kInput), items, display, [this, lid, plugins](int i) {
        std::string v = i <= 0 || i > static_cast<int>(plugins.size()) ? "" : plugins[static_cast<size_t>(i - 1)].screen;
        patchLayer(lid, [&](Json& l) { l.set("pluginScreen", Json::String(v)); });
      });
    }
    ghostButton(tx("이 {0} 삭제", {KindLabel(KindOf(kind))}), Glyph::Trash,
                [this, lid] {
                  removeLayers({lid});
                  sel_.clear();
                },
                theme::rose);
  } else if (screen_ == "title" && (id == "text" || id == "subtitle")) {
    const Json& t = p["title"];
    if (id == "text") {
      textInput("gui:title:text", labelled(tx("제목"), kInput), Ws(t["titleText"]),
                [setTitle](const std::wstring& v) { setTitle([&](Json& tt) { tt.set("titleText", Json::String(Narrow(v))); }); });
      numColor("gui:title:size", tx("크기"), t["titleSize"].asNumber(), tx("색"), t["titleColor"].str(),
               [setTitle](double v) { setTitle([&](Json& tt) { tt.set("titleSize", Json::Number(v)); }); },
               [setTitle](const std::string& c) { setTitle([&](Json& tt) { tt.set("titleColor", Json::String(c)); }); });
      fontField(tx("글꼴"), t["titleFont"], tx("타이틀 폰트 사용"),
                [setTitle, setRef](const std::string& ref) { setTitle([&](Json& tt) { setRef(tt, "titleFont", ref); }); });
    } else {
      numberInput("gui:title:subsize", labelled(tx("부제목 크기"), kSmallInput), t["subtitleSize"].asNumber(),
                  [setTitle](double v) { setTitle([&](Json& tt) { tt.set("subtitleSize", Json::Number(v)); }); });
      fontField(tx("글꼴"), t["subtitleFont"], tx("제목 글꼴 사용"),
                [setTitle, setRef](const std::string& ref) { setTitle([&](Json& tt) { setRef(tt, "subtitleFont", ref); }); });
    }
  } else if (screen_ == "title" && id == "logo") {
    imageRow(tx("로고 이미지"), p["title"]["logoImagePath"].str(),
             [this, setTitle] {
               std::string rel;
               std::optional<GuiBox> nat;
               if (!pickGuiImage(rel, &nat)) return;
               setTitle([&](Json& t) {
                 t.set("logoImagePath", Json::String(rel));
                 SetBox(Obj(t, "logoBox"), nat);
               });
             },
             [this, setTitle] {
               setTitle([&](Json& t) { t.set("logoImagePath", Json::String("")); });
               sel_.clear();
             });
    naturalButton(p["title"]["logoImagePath"].str(), [setTitle](double w, double h) {
      setTitle([&](Json& t) {
        Json& b = Obj(t, "logoBox");
        b.set("w", Json::Number(w));
        b.set("h", Json::Number(h));
      });
    });
  } else if (screen_ == "say" && (id == "textbox" || id == "namebox")) {
    std::string key = id;
    imageRow(key == "textbox" ? tx("대사창 이미지") : tx("이름표 이미지"), p["slots"][key].str(), [this, key] {
      std::string rel;
      std::optional<GuiBox> nat;
      if (!pickGuiImage(rel, &nat)) return;
      update([&](Json& pr) {
        Obj(pr, "slots").set(key, Json::String(rel));
        if (key == "textbox" && nat) {
          if (!pr["layout"].isObject()) pr.set("layout", CreateDefaultUiLayout());
          SetBox(Obj(Obj(pr, "layout"), "textbox"), nat);
        }
      });
    }, nullptr);
    if (key == "textbox")
      naturalButton(p["slots"]["textbox"].str(), [this](double w, double h) {
        update([&](Json& pr) {
          if (!pr["layout"].isObject()) pr.set("layout", CreateDefaultUiLayout());
          Json& b = Obj(Obj(pr, "layout"), "textbox");
          b.set("w", Json::Number(w));
          b.set("h", Json::Number(h));
        });
      });
    else
      numColor("gui:say:namesize", tx("이름 크기"), p["text"]["nameSize"].asNumber(), tx("이름 색"), p["text"]["nameColor"].str(),
               [this](double v) { update([&](Json& pr) { Obj(pr, "text").set("nameSize", Json::Number(v)); }); },
               [this](const std::string& c) { update([&](Json& pr) { Obj(pr, "text").set("nameColor", Json::String(c)); }); });
  } else if (screen_ == "say" && id == "dialogue") {
    numColor("gui:say:dialoguesize", tx("대사 크기"), p["text"]["dialogueSize"].asNumber(), tx("대사 색"), p["text"]["dialogueColor"].str(),
             [this](double v) { update([&](Json& pr) { Obj(pr, "text").set("dialogueSize", Json::Number(v)); }); },
             [this](const std::string& c) { update([&](Json& pr) { Obj(pr, "text").set("dialogueColor", Json::String(c)); }); });
  } else if (screen_ == "say" && id == "choices") {
    for (const char* key : {"choiceIdle", "choiceHover"}) {
      std::string k = key;
      imageRow(k == "choiceIdle" ? tx("선택지 기본 이미지") : tx("선택지 호버 이미지"), p["slots"][k].str(), [this, k] {
        std::string rel;
        if (pickGuiImage(rel)) update([&](Json& pr) { Obj(pr, "slots").set(k, Json::String(rel)); });
      }, nullptr);
    }
    const Json& t = p["text"];
    buttonStyleFields("gui:say:choice", t["choiceColor"].str(), t["choiceHoverColor"].str(), t["choiceSize"].asNumber(),
                      [this](const std::string& c, const std::string& hc, double s) {
                        update([&](Json& pr) {
                          Json& tt = Obj(pr, "text");
                          tt.set("choiceSize", Json::Number(s));
                          tt.set("choiceColor", Json::String(c));
                          tt.set("choiceHoverColor", Json::String(hc));
                        });
                      });
  } else if (IsGameMenu(screen_) && id == "title") {
    const Json& gm = p["gameMenus"][screen_];
    textInput("gui:gm:" + screen_ + ":title", labelled(tx("제목 문구"), kInput), Ws(gm["titleText"]),
              [this](const std::wstring& v) { setGm([&](Json& m) { m.set("titleText", Json::String(Narrow(v))); }); });
    numColor("gui:gm:" + screen_ + ":titlesize", tx("크기"), gm["titleSize"].asNumber(), tx("색"), gm["titleColor"].str(),
             [this](double v) { setGm([&](Json& m) { m.set("titleSize", Json::Number(v)); }); },
             [this](const std::string& c) { setGm([&](Json& m) { m.set("titleColor", Json::String(c)); }); });
    fontField(tx("글꼴"), gm["titleFont"], tx("UI 폰트 사용"), [this, setRef](const std::string& ref) { setGm([&](Json& m) { setRef(m, "titleFont", ref); }); });
  } else if (IsGameMenu(screen_) && id == "panel") {
    const Json& gm = p["gameMenus"][screen_];
    // window colour (#rrggbbaa): swatch and opacity
    std::string v = gm["panelColor"].str("#000000b3");
    if (v.empty()) v = "#000000b3";
    std::string rgb = v.size() >= 7 && v[0] == '#' ? v.substr(0, 7) : "#000000";
    double alpha = 1.0;
    if (v.size() >= 9 && v[0] == '#') {
      unsigned aa = 255;
      if (sscanf_s(v.c_str() + 7, "%02x", &aa) == 1) alpha = aa / 255.0;
    }
    auto hex2 = [](double a) {
      char buf[4];
      int iv = std::clamp(static_cast<int>(std::lround(a * 255.0)), 0, 255);
      snprintf(buf, sizeof buf, "%02x", iv);
      return std::string(buf);
    };
    RectF row = take(18 + 4 + kSmallInput);
    y_ += 10;
    auto cols = split(row, 2);
    g.text(tx("창 색"), {cols[0].x, cols[0].y, cols[0].w, 18}, {13.0f}, theme::muted);
    g.text(tx("불투명도 {0}%", {std::to_wstring(static_cast<int>(std::lround(alpha * 100)))}), {cols[1].x, cols[1].y, cols[1].w, 18}, {13.0f}, theme::muted);
    colorBox({cols[0].x, cols[0].y + 22, cols[0].w, kSmallInput}, rgb,
             [this, alpha, hex2](const std::string& c) { setGm([&](Json& m) { m.set("panelColor", Json::String(c.substr(0, 7) + hex2(alpha))); }); });
    slider("gui:gm:" + screen_ + ":alpha", {cols[1].x, cols[1].y + 22, cols[1].w, kSmallInput}, alpha, 0, 1, 0.05,
           [this, rgb, hex2](double a) { setGm([&](Json& m) { m.set("panelColor", Json::String(rgb + hex2(a))); }); });
    imageRow(tx("창 이미지 (색 대신)"), gm["panelImage"].str(),
             [this] {
               std::string rel;
               std::optional<GuiBox> nat;
               if (!pickGuiImage(rel, &nat)) return;
               setGm([&](Json& m) {
                 m.set("panelImage", Json::String(rel));
                 if (!m["panel"].isObject()) m.set("panel", BoxJson({0.12, 0.08, std::nullopt, std::nullopt}));
                 SetBox(Obj(m, "panel"), nat);
               });
             },
             [this] { setGm([&](Json& m) { m.set("panelImage", Json::String("")); }); });
    naturalButton(gm["panelImage"].str(), [this](double w, double h) {
      setGm([&](Json& m) {
        if (!m["panel"].isObject()) m.set("panel", BoxJson({0.12, 0.08, std::nullopt, std::nullopt}));
        Json& b = Obj(m, "panel");
        b.set("w", Json::Number(w));
        b.set("h", Json::Number(h));
      });
    });
  }
  y_ += 6;
}

void GuiPresetView::paintScreenSettings() {
  Gfx& g = *gfx_;
  Json* pp = preset();
  if (!pp) return;
  const Json& p = *pp;
  auto checkRow = [&](const std::wstring& label, bool on, std::function<void(bool)> set) {
    RectF row = take(24);
    y_ += 10;
    checkbox(row, label, on, std::move(set));
  };
  auto uploadInto = [this](std::function<void(Json&, const std::string&)> apply) {
    return [this, apply] {
      std::string rel;
      if (pickGuiImage(rel)) update([&](Json& pr) { apply(pr, rel); });
    };
  };
  auto paragraph = [&](const std::wstring& msg) {
    int lines = std::max(1, g.countLines(msg, col_.w, {13.0f}, 20));
    g.textBlock(msg, take(lines * 20.0f), {13.0f}, theme::muted, 20, lines);
    y_ += 10;
  };

  if (screen_ == "title") {
    const Json& t = p["title"];
    auto setT = [this](std::function<void(Json&)> fn) { update([&](Json& pr) { fn(Obj(pr, "title")); }); };
    sectionHead(tx("타이틀 화면 설정"));
    {
      const std::string def = "assets/gui/main_menu.jpg";
      std::string cur = t["backgroundPath"].str();
      std::vector<std::pair<std::string, std::wstring>> opts = {{def, tx("Ren'Py 기본 타이틀 배경")}};
      for (const Json& bg : project()["backgrounds"].items()) opts.push_back({bg["filePath"].str(), Ws(bg["name"])});
      if (std::none_of(opts.begin(), opts.end(), [&](const auto& o) { return o.first == cur; })) opts.push_back({cur, tx("업로드한 이미지")});
      std::vector<PopupItem> items;
      std::wstring display;
      for (const auto& o : opts) {
        if (o.first == cur && display.empty()) display = o.second;
        items.push_back({o.second, L"", o.first == cur, false});
      }
      Form::select(labelled(tx("배경"), kInput), items, display, [setT, opts](int i) {
        if (i < 0 || i >= static_cast<int>(opts.size())) return;
        std::string v = opts[static_cast<size_t>(i)].first;
        setT([&](Json& tt) { tt.set("backgroundPath", Json::String(v)); });
      });
    }
    imageRow(tx("배경 이미지 직접 선택"), t["backgroundPath"].str(), uploadInto([](Json& pr, const std::string& rel) { Obj(pr, "title").set("backgroundPath", Json::String(rel)); }), nullptr);
    checkRow(tx("사이드 오버레이"), t["useOverlay"].asBool(), [setT](bool v) { setT([&](Json& tt) { tt.set("useOverlay", Json::Bool(v)); }); });
    if (t["useOverlay"].asBool())
      imageRow(tx("오버레이 이미지"), t["overlayPath"].str(), uploadInto([](Json& pr, const std::string& rel) { Obj(pr, "title").set("overlayPath", Json::String(rel)); }), nullptr);
    if (!Truthy(t["logoImagePath"]))
      imageRow(tx("로고 추가"), "", [this, setT] {
        std::string rel;
        std::optional<GuiBox> nat;
        if (!pickGuiImage(rel, &nat)) return;
        setT([&](Json& tt) {
          tt.set("logoImagePath", Json::String(rel));
          SetBox(Obj(tt, "logoBox"), nat);
        });
        selectOnly("logo");
      }, nullptr);
    textInput("gui:title:subtitle", labelled(tx("부제목 (비우면 숨김)"), kInput), Ws(t["subtitleText"]),
              [setT](const std::wstring& v) { setT([&](Json& tt) { tt.set("subtitleText", Json::String(Narrow(v))); }); });
    {
      RectF l = take(18);
      g.text(tx("메뉴 버튼 글자"), l, {13.0f}, theme::muted);
      y_ += 4;
      buttonStyleFields("gui:title:menu", t["menuTextColor"].str(), t["menuHoverColor"].str(), t["menuFontSize"].asNumber(),
                        [setT](const std::string& c, const std::string& hc, double s) {
                          setT([&](Json& tt) {
                            tt.set("menuTextColor", Json::String(c));
                            tt.set("menuHoverColor", Json::String(hc));
                            tt.set("menuFontSize", Json::Number(s));
                          });
                        });
    }
    {
      std::string cur = t["mainMenuBgmId"].str();
      std::vector<std::pair<std::string, std::wstring>> opts = {{"", tx("사용 안 함")}};
      for (const Json& a : project()["audio"].items())
        if (a["category"].str() == "bgm") opts.push_back({a["id"].str(), Ws(a["name"])});
      std::vector<PopupItem> items;
      std::wstring display = opts[0].second;
      for (const auto& o : opts) {
        if (o.first == cur) display = o.second;
        items.push_back({o.second, L"", o.first == cur, false});
      }
      Form::select(labelled(tx("타이틀 배경음악"), kInput), items, display, [setT, opts](int i) {
        if (i < 0 || i >= static_cast<int>(opts.size())) return;
        std::string v = opts[static_cast<size_t>(i)].first;
        setT([&](Json& tt) { tt.set("mainMenuBgmId", Json::String(v)); });
      });
    }
    return;
  }
  if (screen_ == "say") {
    sectionHead(tx("대화 화면 설정"));
    checkRow(tx("퀵 메뉴 표시"), p["text"]["showQuickMenu"].asBool(),
             [this](bool v) { update([&](Json& pr) { Obj(pr, "text").set("showQuickMenu", Json::Bool(v)); }); });
    {
      RectF l = take(18);
      g.text(tx("퀵 메뉴 글자"), l, {13.0f}, theme::muted);
      y_ += 4;
      const Json& qs = p["quickStyle"];
      buttonStyleFields("gui:say:quick", qs["color"].str(), qs["hoverColor"].str(), qs["size"].asNumber(),
                        [this](const std::string& c, const std::string& hc, double s) {
                          update([&](Json& pr) {
                            Json& q = Obj(pr, "quickStyle");
                            q.set("color", Json::String(c));
                            q.set("hoverColor", Json::String(hc));
                            q.set("size", Json::Number(s));
                          });
                        });
    }
    checkRow(tx("미리보기에 선택지 함께 보기"), showChoices_, [this](bool v) { showChoices_ = v; });
    const std::pair<const char*, const char*> slots[] = {{"nvl", "NVL 전체창 배경"}, {"frame", "팝업 · 입력창 프레임"}, {"notifyBg", "알림 배너"}};
    for (const auto& s : slots) {
      std::string key = s.first;
      imageRow(tx(s.second), p["slots"][key].str(), uploadInto([key](Json& pr, const std::string& rel) { Obj(pr, "slots").set(key, Json::String(rel)); }), nullptr);
    }
    return;
  }
  if (IsGameMenu(screen_)) {
    const Json& gm = p["gameMenus"][screen_];
    bool overlay = screen_ == "history" && gm["historyMode"].str() == "overlay";
    Json fsDefault = CreateDefaultFileSlots();
    const Json& fs = gm["slots"].isObject() ? gm["slots"] : fsDefault;
    std::string gmTitle = gm["titleText"].str();
    sectionHead(tx("{0} 화면 설정", {gmTitle.empty() ? tx("메뉴") : Widen(gmTitle)}));
    if (screen_ == "history") {
      std::string mode = gm["historyMode"].str("menu");
      if (mode.empty()) mode = "menu";
      segmented(tx("기록 표시 방식"), {{"menu", tx("Ren'Py 기본 화면")}, {"overlay", tx("게임 위 창")}}, mode, [this](const std::string& m) {
        update([&](Json& pr) {
          Json& cur = Obj(Obj(pr, "gameMenus"), "history");
          cur.set("historyMode", Json::String(m));
          if (m != "overlay") return;
          // Bring the title, list and return button inside the window the first time.
          GuiBox pn = cur["panel"].isObject() ? BoxOf(cur["panel"]) : GuiBox{0.12, 0.08, 0.76, 0.8};
          double pw = pn.w.value_or(0.76), ph = pn.h.value_or(0.8);
          auto inside = [&](const GuiBox& b) { return b.x >= pn.x && b.y >= pn.y && b.x + b.w.value_or(0) <= pn.x + pw && b.y + b.h.value_or(0) <= pn.y + ph; };
          cur.set("panel", BoxJson(pn));
          if (!inside(BoxOf(cur["content"]))) cur.set("content", BoxJson({Round4(pn.x + 0.03), Round4(pn.y + 0.11), Round4(pw - 0.06), Round4(ph - 0.2)}));
          if (!inside(BoxOf(cur["titlePos"]))) cur.set("titlePos", BoxJson({Round4(pn.x + 0.03), Round4(pn.y + 0.03), std::nullopt, std::nullopt}));
          if (Json* bs = cur.find("buttons"))
            for (Json& b : bs->items())
              if (b["id"].str() == "nav_return" && !inside(BoxOf(b))) {
                b.set("x", Json::Number(Round4(pn.x + 0.03)));
                b.set("y", Json::Number(Round4(pn.y + ph - 0.07)));
              }
        });
      });
    }
    if (overlay) {
      paragraph(tx("게임 화면이 그대로 보이는 상태에서 기록 창이 열립니다. 기록 창·내용·제목·돌아가기 버튼을 드래그해 배치하세요. 창 색과 이미지는 ‘기록 창’을 선택해 바꿉니다."));
    } else {
      imageRow(tx("배경 이미지"), gm["background"].str(), [this] {
        std::string rel;
        if (pickGuiImage(rel)) setGm([&](Json& m) { m.set("background", Json::String(rel)); });
      }, nullptr);
      checkRow(tx("오버레이"), gm["useOverlay"].asBool(), [this](bool v) { setGm([&](Json& m) { m.set("useOverlay", Json::Bool(v)); }); });
      if (gm["useOverlay"].asBool())
        imageRow(tx("오버레이 이미지"), gm["overlay"].str(), [this] {
          std::string rel;
          if (pickGuiImage(rel)) setGm([&](Json& m) { m.set("overlay", Json::String(rel)); });
        }, nullptr);
    }
    if (screen_ == "save" || screen_ == "load") {
      std::string layout = fs["layout"].str("grid3x2");
      segmented(tx("슬롯 배치"), {{"grid3x2", L"3 × 2"}, {"grid4x3", L"4 × 3"}, {"list", tx("목록 (스크롤)")}}, layout,
                [this](const std::string& l) { setGm([&](Json& m) { fitSlots(m, l); }); });
      {
        RectF row = take(18 + 4 + kSmallInput);
        y_ += 10;
        auto cols = split(row, 3);
        const std::wstring labels[3] = {tx("슬롯 너비"), tx("슬롯 높이"), tx("간격")};
        for (int i = 0; i < 3; ++i) g.text(labels[i], {cols[i].x, cols[i].y, cols[i].w, 18}, {13.0f}, theme::muted);
        double Wd = W(), Hd = H();
        numberInput("gui:slots:" + screen_ + ":w", {cols[0].x, cols[0].y + 22, cols[0].w, kSmallInput}, std::round(fs["slotW"].asNumber() * Wd),
                    [this, Wd](double v) { setSlots([&](Json& s) { s.set("slotW", Json::Number(Round4(std::max(20.0, v) / Wd))); }); });
        numberInput("gui:slots:" + screen_ + ":h", {cols[1].x, cols[1].y + 22, cols[1].w, kSmallInput}, std::round(fs["slotH"].asNumber() * Hd),
                    [this, Hd](double v) { setSlots([&](Json& s) { s.set("slotH", Json::Number(Round4(std::max(20.0, v) / Hd))); }); });
        numberInput("gui:slots:" + screen_ + ":sp", {cols[2].x, cols[2].y + 22, cols[2].w, kSmallInput}, fs["spacing"].asNumber(),
                    [this](double v) { setSlots([&](Json& s) { s.set("spacing", Json::Number(std::max(0.0, v))); }); });
      }
      if (layout == "list")
        numberInput("gui:slots:" + screen_ + ":count", labelled(tx("페이지당 슬롯 수"), kSmallInput), fs["listCount"].asNumber(),
                    [this](double v) { setSlots([&](Json& s) { s.set("listCount", Json::Number(std::max(1.0, std::min(50.0, v)))); }); });
      imageRow(tx("슬롯 기본 이미지"), fs["idleImage"].str(),
               [this] {
                 std::string rel;
                 std::optional<GuiBox> nat;
                 if (!pickGuiImage(rel, &nat)) return;
                 setSlots([&](Json& s) {
                   s.set("idleImage", Json::String(rel));
                   if (nat && nat->w && nat->h) {
                     s.set("slotW", Json::Number(*nat->w));
                     s.set("slotH", Json::Number(*nat->h));
                   }
                 });
               },
               [this] { setSlots([&](Json& s) { s.set("idleImage", Json::String("")); }); });
      imageRow(tx("슬롯 호버 이미지"), fs["hoverImage"].str(),
               [this] {
                 std::string rel;
                 if (pickGuiImage(rel)) setSlots([&](Json& s) { s.set("hoverImage", Json::String(rel)); });
               },
               [this] { setSlots([&](Json& s) { s.set("hoverImage", Json::String("")); }); });
      {
        RectF row = take(18 + 4 + kSmallInput);
        y_ += 10;
        auto cols = split(row, 2);
        g.text(tx("슬롯 글자 크기"), {cols[0].x, cols[0].y, cols[0].w, 18}, {13.0f}, theme::muted);
        g.text(tx("슬롯 글자 색"), {cols[1].x, cols[1].y, cols[1].w, 18}, {13.0f}, theme::muted);
        numberInput("gui:slots:" + screen_ + ":ts", {cols[0].x, cols[0].y + 22, cols[0].w, kSmallInput}, fs["textSize"].asNumber(),
                    [this](double v) { setSlots([&](Json& s) { s.set("textSize", Json::Number(v)); }); });
        colorBox({cols[1].x, cols[1].y + 22, cols[1].w, kSmallInput}, fs["textColor"].str(),
                 [this](const std::string& c) { setSlots([&](Json& s) { s.set("textColor", Json::String(c)); }); });
      }
      checkRow(tx("저장 이름 표시"), fs["showName"].asBool(), [this](bool v) { setSlots([&](Json& s) { s.set("showName", Json::Bool(v)); }); });
      std::string other = screen_ == "save" ? "load" : "save";
      ghostButton(other == "load" ? tx("불러오기 화면에도 같은 슬롯 적용") : tx("저장 화면에도 같은 슬롯 적용"), Glyph::Copy, [this, other] {
        update([&](Json& pr) {
          Json& menus = Obj(pr, "gameMenus");
          Json src = menus[screen_]["slots"].isObject() ? menus[screen_]["slots"] : CreateDefaultFileSlots();
          Obj(menus, other).set("slots", src);
        });
      });
    }
    {
      RectF l = take(18);
      g.text(tx("메뉴 버튼 글자"), l, {13.0f}, theme::muted);
      y_ += 4;
      const Json& bs = gm["buttonStyle"];
      buttonStyleFields("gui:gm:" + screen_ + ":style", bs["color"].str(), bs["hoverColor"].str(), bs["size"].asNumber(),
                        [this](const std::string& c, const std::string& hc, double s) {
                          setGm([&](Json& m) {
                            Json& b = Obj(m, "buttonStyle");
                            b.set("color", Json::String(c));
                            b.set("hoverColor", Json::String(hc));
                            b.set("size", Json::Number(s));
                          });
                        });
    }
    ghostButton(tx("다른 메뉴 화면에도 같은 배치 적용"), Glyph::Copy, [this] {
      std::wstring q = tx("이 화면의 배경·버튼·내용 영역·제목 배치를 다른 메뉴 화면(기록/저장/불러오기/설정)에도 똑같이 적용할까요? 각 화면의 제목 문구, 기록 창, 슬롯 설정은 유지됩니다.");
      if (MessageBoxW(h_.owner, q.c_str(), L"RenNode Studio", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
      update(
          [&](Json& pr) {
            Json& menus = Obj(pr, "gameMenus");
            Json src = menus[screen_];
            for (const char* mid : kGameMenuIds) {
              if (screen_ == mid) continue;
              Json& dst = Obj(menus, mid);
              for (const char* k : kSharedMenuKeys) {
                const Json& v = src[k];
                if (v.isNull()) dst.erase(k);
                else dst.set(k, v);
              }
            }
          },
          true);
    });
    return;
  }
  sectionHead(tx("플러그인 화면"));
  paragraph(tx("플러그인이 정의한 화면 위에 에셋을 추가로 배치할 수 있습니다. 화면 자체의 내용은 플러그인 코드가 그립니다."));
}

void GuiPresetView::paintPresetTab() {
  Json* pp = preset();
  if (!pp) return;
  const Json& p = *pp;
  sectionHead(tx("프리셋"));
  textInput("gui:preset:" + p["id"].str() + ":name", labelled(tx("이름"), kInput), Ws(p["name"]),
            [this](const std::wstring& v) { update([&](Json& pr) { pr.set("name", Json::String(Narrow(v))); }); });
  {
    RectF row = take(kInput);
    y_ += 10;
    auto cols = split(row, 2);
    button(cols[0], tx("복제"), Btn::Ghost, false, [this] { duplicatePreset(); }, Glyph::Copy, true);
    button(cols[1], tx("ZIP 내보내기"), Btn::Ghost, false, [this] { exportZip(); }, Glyph::Download, true);
  }
  if (project()["uiPresets"].size() > 1 && !p["isBuiltinBase"].asBool())
    ghostButton(tx("프리셋 삭제"), Glyph::Trash, [this] { deletePreset(); }, theme::rose);
}

void GuiPresetView::paintFontsTab() {
  Gfx& g = *gfx_;
  sectionHead(tx("프로젝트 폰트"));
  const struct {
    const char* key;
    const char* label;
    const char* inherit;
    const char* sample;
  } roles[] = {
      {"global", "전체 기본", "Ren'Py 프로젝트 기본값", "가나다라 ABC 123"},
      {"dialogue", "대사", "전체 기본 폰트 사용", "“오늘은 날씨가 좋네.”"},
      {"name", "화자 이름표", "전체 기본 폰트 사용", "에일린"},
      {"ui", "UI · 메뉴 · 선택지", "전체 기본 폰트 사용", "불러오기  설정  종료"},
      {"title", "타이틀 제목", "UI 폰트 사용", "게임 제목"},
  };
  const Json& fonts = project()["settings"]["fonts"];
  ProjectDoc* doc = h_.doc;
  AssetPathFn asset = [doc](const std::string& rel) { return doc->assetPath(rel); };
  for (const auto& r : roles) {
    std::string key = r.key;
    RectF head = take(20);
    g.text(tx(r.label), head, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink2);
    // sample in the role's effective font
    FontSpec spec = key == "title" ? FontFor(project(), asset, {&fonts["title"], &fonts["ui"], &fonts["global"]})
                                   : FontFor(project(), asset, {&fonts[key], &fonts["global"]});
    RichText rt;
    rt.font = spec;
    rt.size = 14;
    std::wstring sample = tx(r.sample);
    D2D1_SIZE_F sz = g.richSize(sample, rt);
    g.pushClip({head.x + head.w * 0.45f, head.y, head.w * 0.55f, head.h});
    g.richText(sample, head.right() - sz.width, head.y + (head.h - sz.height) / 2, rt, theme::muted);
    g.popClip();
    y_ += 4;
    std::wstring roleLabel = tx(r.label);
    fontSelect(take(kInput), fonts[key].str(), tx(r.inherit), [this, key, roleLabel](const std::string& ref) {
      if (project()["settings"]["fonts"][key].str() == ref) return;
      std::vector<FontOverrideGroup> groups = FontOverrides(project(), key);
      auto apply = [this, key, ref](bool clear) {
        SetFontRole(project(), key, ref, clear);
        touched();
      };
      if (groups.empty() || !h_.askFontChange) {
        apply(false);
        return;
      }
      std::vector<std::pair<std::wstring, int>> list;
      for (const FontOverrideGroup& g : groups) list.push_back({g.label, g.count});
      h_.askFontChange(roleLabel, list, apply);
    });
    y_ += 12;
  }
  {
    std::wstring msg = tx("버튼·텍스트·제목은 요소를 선택해 개별 폰트를 지정할 수 있습니다. 캐릭터별 폰트는 [에셋 관리 → 캐릭터], 대사 한 줄은 텍스트 노드에서 지정합니다.");
    int lines = std::max(1, g.countLines(msg, col_.w, {12.5f}, 19));
    g.textBlock(msg, take(lines * 19.0f), {12.5f}, theme::faint, 19, lines);
    y_ += 16;
  }
  const Json& list = project()["fonts"];
  RectF h2 = take(24);
  g.text(tx("게임에 포함되는 폰트 (") + std::to_wstring(list.size()) + L")", h2, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink2);
  if (h_.pickSystemFont) {
    std::wstring addLbl = tx("시스템 폰트 추가");
    float aw = g.measure(addLbl, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 26;
    button({h2.right() - aw, h2.y, aw, 24}, addLbl, Btn::Ghost, false, [this] {
      h_.pickSystemFont(tx("시스템 폰트 추가"), [this](const std::string&) { touched(); });
    }, Glyph::Plus, true, 12.0f);
  }
  y_ += 8;
  if (list.size() == 0) {
    g.text(tx("폰트를 선택하면 여기에 추가됩니다."), take(20), {12.5f}, theme::faint);
    return;
  }
  for (const Json& f : list.items()) {
    RectF row = take(36);
    y_ += 4;
    g.fillRound(row, theme::radiusInner, theme::paper);
    g.strokeRound({row.x + 0.5f, row.y + 0.5f, row.w - 1, row.h - 1}, theme::radiusInner, theme::rule);
    std::string id = f["id"].str();
    std::wstring name = Ws(f["name"]);
    int used = FontUsageCount(project(), id);
    std::wstring usage = used ? tx("사용 {0}", {std::to_wstring(used)}) : tx("미사용");
    TextStyle us{12.5f};
    float uw = g.measure(usage, us) + 4;
    RectF del{row.right() - 6 - 24, row.y + 6, 24, 24};
    g.text(usage, {del.x - 6 - uw, row.y, uw, row.h}, us, theme::faint);
    // the name in its own font
    RichText rt;
    rt.font = FontFor(project(), asset, {&f["id"]});
    rt.size = 14;
    D2D1_SIZE_F sz = g.richSize(name, rt);
    RectF nameBox{row.x + 10, row.y, del.x - 6 - uw - 8 - row.x - 10, row.h};
    g.pushClip(nameBox);
    g.richText(name, nameBox.x, row.y + (row.h - sz.height) / 2, rt, theme::ink);
    g.popClip();
    iconButton(del, Glyph::Trash, theme::rose, true, [this, id, name, used] {
      if (used) {
        std::wstring q = tx("'{0}' 폰트를 삭제할까요? 사용 중인 {1}곳은 기본 폰트로 바뀝니다.", {name, std::to_wstring(used)});
        if (MessageBoxW(h_.owner, q.c_str(), L"RenNode Studio", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
      }
      DeleteProjectFont(project(), id);
      touched();
    });
  }
}
