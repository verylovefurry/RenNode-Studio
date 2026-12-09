#include "GuiPresetView.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "AnimatedImages.h"
#include "App.h"
#include "AssetFiles.h"
#include "CollabDraw.h"
#include "GuiPresetZip.h"
#include "ProjectDefaults.h"
#include "Theme.h"
#include "Utf.h"

// Canvas, input and commands of the GUI preset editor; the side panels are in GuiPresetPanels.cpp.

namespace {
constexpr float kListW = 208, kSideW = 340, kBarH = 44, kPad = 24;
constexpr float kZoomMin = 0.1f, kZoomMax = 4.0f;
const wchar_t kImagePatterns[] = L"*.png;*.jpg;*.jpeg;*.webp;*.gif;*.bmp;*.avif;*.svg";

float ClampZoom(float z) { return std::min(kZoomMax, std::max(kZoomMin, z)); }
double Round3(double v) { return std::round(v * 1000) / 1000; }
double Round4(double v) { return std::round(v * 10000) / 10000; }
double Clamp(double v, double lo, double hi) { return std::min(hi, std::max(lo, v)); }
std::wstring Ws(const Json& j) { return Widen(j.str()); }

// User-added assets copied with Ctrl+C, shared by every preset and screen.
std::vector<Json> g_guiClipboard;

// Shift held during a move: mostly horizontal locks Y, mostly vertical locks X, otherwise 45°.
void ConstrainShift(float& dx, float& dy) {
  float ax = std::fabs(dx), ay = std::fabs(dy);
  if (ax > ay * 2) {
    dy = 0;
    return;
  }
  if (ay > ax * 2) {
    dx = 0;
    return;
  }
  float m = (ax + ay) / 2;
  dx = (dx > 0 ? 1.0f : dx < 0 ? -1.0f : 0.0f) * m;
  dy = (dy > 0 ? 1.0f : dy < 0 ? -1.0f : 0.0f) * m;
}

std::string NewLayerId() { return "layer_" + Base36Now() + RandomBase36(3); }
}  // namespace

// ---------------------------------------------------------------------------------------------------
// Data

void GuiPresetView::projectChanged() {
  presetId_.clear();
  screen_ = "title";
  sel_.clear();
  guideSel_.clear();
  refX_.clear();
  refY_.clear();
  zoom_.reset();
  scrollX_ = scrollY_ = 0;
  for (float& s : sideScroll_) s = 0;
  listScroll_ = 0;
  drag_ = Drag::None;
  dragStartBoxes_.clear();
  items_.clear();
}

Json* GuiPresetView::preset() {
  Json* list = project().find("uiPresets");
  if (!list || !list->isArray() || list->items().empty()) return nullptr;
  for (Json& p : list->items())
    if (p["id"].str() == presetId_) return &p;
  return &list->items()[0];
}

void GuiPresetView::showScreen(const std::string& presetId, const std::string& screen) {
  if (!presetId.empty())
    for (const Json& u : project()["uiPresets"].items())
      if (u["id"].str() == presetId) presetId_ = presetId;
  if (!screen.empty()) {
    std::vector<ScreenTab> tabs = ScreenTabs(project());
    if (std::any_of(tabs.begin(), tabs.end(), [&](const ScreenTab& t) { return t.id == screen; })) screen_ = screen;
  }
  sel_.clear();
  guideSel_.clear();
  if (h_.invalidate) h_.invalidate();
}

std::string GuiPresetView::presetIdOf() {
  Json* p = preset();
  return p ? (*p)["id"].str() : "";
}

void GuiPresetView::touched() {
  h_.doc->markDirty();
  if (h_.changed) h_.changed();
  if (h_.invalidate) h_.invalidate();
}

void GuiPresetView::update(const std::function<void(Json&)>& fn, bool newStep) {
  Json* p = preset();
  if (!p) return;
  h_.doc->pushGuiHistory(newStep ? "" : "gui:" + (*p)["id"].str());
  fn(*p);
  PruneAnimations(project());
  touched();
}

std::vector<GuiElement> GuiPresetView::elements() {
  Json* p = preset();
  return p ? ElementsOf(*p, screen_) : std::vector<GuiElement>{};
}

std::vector<std::string> GuiPresetView::liveSel() {
  std::vector<GuiElement> els = elements();
  std::vector<std::string> out;
  for (const std::string& id : sel_)
    if (std::any_of(els.begin(), els.end(), [&](const GuiElement& e) { return e.id == id; })) out.push_back(id);
  return out;
}

std::optional<GuiBox> GuiPresetView::boxOf(const Json& p, const std::string& id) {
  for (const GuiElement& e : ElementsOf(p, screen_))
    if (e.id == id) return e.box;
  return std::nullopt;
}

void GuiPresetView::select(const std::string& id, bool additive) {
  guideSel_.clear();
  if (id.empty()) {
    sel_.clear();
    return;
  }
  auto it = std::find(sel_.begin(), sel_.end(), id);
  if (additive) {
    if (it != sel_.end()) sel_.erase(it);
    else sel_.push_back(id);
    return;
  }
  // Pressing an element already in a multi-selection keeps the group (to drag it together).
  if (it != sel_.end() && sel_.size() > 1) {
    sel_.erase(it);
    sel_.push_back(id);
  } else {
    sel_ = {id};
  }
}

void GuiPresetView::selectOnly(const std::string& id) {
  sel_.clear();
  if (!id.empty()) sel_.push_back(id);
}

void GuiPresetView::onChange(const std::string& id, const GuiBox& box) {
  std::vector<std::string> live = liveSel();
  update([&](Json& p) {
    bool inGroup = std::find(live.begin(), live.end(), id) != live.end() && live.size() > 1;
    std::vector<std::string> group = inGroup ? live : std::vector<std::string>{id};
    std::optional<GuiBox> base;
    auto it = dragStartBoxes_.find(id);
    if (it != dragStartBoxes_.end()) base = it->second;
    else base = boxOf(p, id);
    bool resized = base && (box.w != base->w || box.h != base->h);
    if (group.size() == 1 || !base || resized) {
      ApplyBox(p, screen_, id, box);
      return;
    }
    // Moving one selected element moves the others by the same distance.
    double dx = box.x - base->x, dy = box.y - base->y;
    for (const std::string& gid : group) {
      if (gid == id) {
        ApplyBox(p, screen_, gid, box);
        continue;
      }
      std::optional<GuiBox> b0;
      auto bt = dragStartBoxes_.find(gid);
      if (bt != dragStartBoxes_.end()) b0 = bt->second;
      else b0 = boxOf(p, gid);
      if (!b0) continue;
      GuiBox nb = *b0;
      nb.x = Round4(b0->x + dx);
      nb.y = Round4(b0->y + dy);
      ApplyBox(p, screen_, gid, nb);
    }
  });
}

// ---------------------------------------------------------------------------------------------------
// Commands

void GuiPresetView::undo() {
  if (h_.doc->guiUndo()) touched();
}

void GuiPresetView::redo() {
  if (h_.doc->guiRedo()) touched();
}

std::vector<Json> GuiPresetView::selectedLayers() {
  std::set<std::string> ids;
  for (const std::string& id : liveSel())
    if (id.rfind("layer:", 0) == 0) ids.insert(id.substr(6));
  std::vector<Json> out;
  if (Json* p = preset())
    for (const Json& l : LayersOf(*p, screen_).items())
      if (ids.count(l["id"].str())) out.push_back(l);
  return out;
}

std::vector<Json> GuiPresetView::cloneLayers(const std::vector<Json>& layers, double offset) {
  std::vector<Json> out;
  for (const Json& l : layers) {
    Json c = l;
    c.set("id", Json::String(NewLayerId()));
    c.set("x", Json::Number(Round4(l["x"].asNumber() + offset)));
    c.set("y", Json::Number(Round4(l["y"].asNumber() + offset)));
    out.push_back(std::move(c));
  }
  return out;
}

void GuiPresetView::placeLayers(const std::vector<Json>& layers) {
  if (layers.empty()) return;
  update(
      [&](Json& p) {
        if (Json* list = LayersFor(p, screen_))
          for (const Json& l : layers) list->push(l);
      },
      true);
  sel_.clear();
  for (const Json& l : layers) sel_.push_back("layer:" + l["id"].str());
  guideSel_.clear();
}

void GuiPresetView::removeLayers(const std::vector<std::string>& ids) {
  update(
      [&](Json& p) {
        Json* list = LayersFor(p, screen_);
        if (!list) return;
        auto& v = list->items();
        v.erase(std::remove_if(v.begin(), v.end(), [&](const Json& l) { return std::find(ids.begin(), ids.end(), l["id"].str()) != ids.end(); }), v.end());
      },
      true);
}

void GuiPresetView::cmdCopy() {
  std::vector<Json> layers = selectedLayers();
  if (layers.empty()) return;
  g_guiClipboard = layers;
  if (h_.toast) h_.toast(tx("에셋 {0}개를 복사했습니다.", {std::to_wstring(layers.size())}));
}

void GuiPresetView::cmdCut() {
  std::vector<Json> layers = selectedLayers();
  if (layers.empty()) return;
  g_guiClipboard = layers;
  std::vector<std::string> ids;
  for (const Json& l : layers) ids.push_back(l["id"].str());
  removeLayers(ids);
  sel_.clear();
  if (h_.toast) h_.toast(tx("에셋 {0}개를 잘라냈습니다.", {std::to_wstring(layers.size())}));
}

void GuiPresetView::cmdPaste() {
  if (g_guiClipboard.empty()) return;
  std::vector<Json> pasted = cloneLayers(g_guiClipboard, 0.02);
  g_guiClipboard = pasted;  // pasting again offsets once more instead of stacking copies
  placeLayers(pasted);
}

void GuiPresetView::cmdDuplicate() { placeLayers(cloneLayers(selectedLayers(), 0.02)); }

void GuiPresetView::cmdDelete() {
  if (!guideSel_.empty()) {
    deleteGuide(guideSel_);
    return;
  }
  std::vector<Json> layers = selectedLayers();
  if (layers.empty()) return;
  std::vector<std::string> ids;
  for (const Json& l : layers) ids.push_back(l["id"].str());
  removeLayers(ids);
  sel_.clear();
}

void GuiPresetView::cmdSelectAll() {
  guideSel_.clear();
  sel_.clear();
  for (const GuiElement& e : elements()) sel_.push_back(e.id);
}

void GuiPresetView::deselect() {
  sel_.clear();
  guideSel_.clear();
}

void GuiPresetView::addGuide(char axis) {
  std::string id = "guide_" + Base36Now();
  update(
      [&](Json& p) {
        Json g = Json::Object();
        g.set("id", Json::String(id));
        g.set("axis", Json::String(std::string(1, axis)));
        g.set("pos", Json::Number(0.5));
        GuidesFor(p, screen_).push(g);
      },
      true);
  guideSel_ = id;
  (axis == 'x' ? refX_ : refY_) = id;
}

void GuiPresetView::deleteGuide(const std::string& id) {
  update(
      [&](Json& p) {
        auto& v = GuidesFor(p, screen_).items();
        v.erase(std::remove_if(v.begin(), v.end(), [&](const Json& g) { return g["id"].str() == id; }), v.end());
      },
      true);
  if (guideSel_ == id) guideSel_.clear();
}

std::vector<GuiPresetView::Frac> GuiPresetView::selectedRects() {
  std::vector<Frac> out;
  for (const std::string& id : liveSel()) {
    if (IsSlotPart(id)) continue;
    if (const ScreenItem* it = itemById(id))
      out.push_back({id, it->rect.x / W(), it->rect.right() / W(), it->rect.y / H(), it->rect.bottom() / H()});
  }
  return out;
}

void GuiPresetView::moveBy(const std::vector<std::pair<std::string, std::pair<double, double>>>& moves) {
  update(
      [&](Json& p) {
        for (const auto& m : moves) {
          std::optional<GuiBox> b = boxOf(p, m.first);
          if (!b || (m.second.first == 0 && m.second.second == 0)) continue;
          GuiBox nb = *b;
          nb.x = Round4(b->x + m.second.first);
          nb.y = Round4(b->y + m.second.second);
          ApplyBox(p, screen_, m.first, nb);
        }
      },
      true);
}

void GuiPresetView::align(Align mode) {
  std::vector<Frac> rects = selectedRects();
  if (rects.size() > 1) {
    // Several assets line up with each other, using the outer edges of the whole selection.
    double minL = 1e9, maxR = -1e9, minT = 1e9, maxB = -1e9;
    for (const Frac& r : rects) {
      minL = std::min(minL, r.left);
      maxR = std::max(maxR, r.right);
      minT = std::min(minT, r.top);
      maxB = std::max(maxB, r.bottom);
    }
    std::vector<std::pair<std::string, std::pair<double, double>>> moves;
    for (const Frac& r : rects) {
      double w = r.right - r.left, h = r.bottom - r.top;
      double dx = mode == Align::Left ? minL - r.left : mode == Align::HCenter ? (minL + maxR) / 2 - (r.left + w / 2) : mode == Align::Right ? maxR - r.right : 0;
      double dy = mode == Align::Top ? minT - r.top : mode == Align::VCenter ? (minT + maxB) / 2 - (r.top + h / 2) : mode == Align::Bottom ? maxB - r.bottom : 0;
      moves.push_back({r.id, {dx, dy}});
    }
    moveBy(moves);
    return;
  }
  std::vector<std::string> live = liveSel();
  if (live.empty() || IsSlotPart(live.back())) return;
  const std::string id = live.back();
  const ScreenItem* it = itemById(id);
  std::optional<GuiBox> box = preset() ? boxOf(*preset(), id) : std::nullopt;
  if (!it || !box) return;
  double left = it->rect.x / W(), right = it->rect.right() / W(), top = it->rect.y / H(), bottom = it->rect.bottom() / H();
  double gx = 0.5, gy = 0.5;
  for (const Json& g : GuidesOf(*preset(), screen_).items()) {
    if (g["id"].str() == refX_ && g["axis"].str() == "x") gx = g["pos"].asNumber();
    if (g["id"].str() == refY_ && g["axis"].str() == "y") gy = g["pos"].asNumber();
  }
  double dx = 0, dy = 0;
  switch (mode) {
    case Align::Left: dx = gx - right; break;  // "left of the guide": the right edge meets it
    case Align::HCenter: dx = gx - (left + right) / 2; break;
    case Align::Right: dx = gx - left; break;
    case Align::Top: dy = gy - bottom; break;
    case Align::VCenter: dy = gy - (top + bottom) / 2; break;
    case Align::Bottom: dy = gy - top; break;
  }
  GuiBox nb = *box;
  nb.x = Round4(box->x + dx);
  nb.y = Round4(box->y + dy);
  update([&](Json& p) { ApplyBox(p, screen_, id, nb); }, true);
}

namespace {
struct Range {
  double a, b;
  bool byGuides;
};
Range RangeOf(const Json& guides, char axis) {
  std::vector<double> pos;
  for (const Json& g : guides.items())
    if (g["axis"].str() == std::string(1, axis)) pos.push_back(g["pos"].asNumber());
  if (pos.size() >= 2) return {*std::min_element(pos.begin(), pos.end()), *std::max_element(pos.begin(), pos.end()), true};
  return {0, 1, false};
}
}  // namespace

void GuiPresetView::distribute(char axis, int ref) {
  std::vector<Frac> rects = selectedRects();
  auto span = [axis](const Frac& r) { return axis == 'x' ? std::make_pair(r.left, r.right) : std::make_pair(r.top, r.bottom); };
  std::stable_sort(rects.begin(), rects.end(), [&](const Frac& a, const Frac& b) {
    auto sa = span(a), sb = span(b);
    return (sa.first + sa.second) / 2 < (sb.first + sb.second) / 2;
  });
  if (rects.size() < 2 || !preset()) return;
  Range rg = RangeOf(GuidesOf(*preset(), screen_), axis);
  size_t n = rects.size();
  auto size = [&](const Frac& r) { return span(r).second - span(r).first; };
  // The first element touches the start of the range and the last one its end; the reference points
  // (start edge, centre or end edge) of everything between are spaced evenly.
  auto point = [&](const Frac& r, double start) { return ref == 0 ? start : ref == 1 ? start + size(r) / 2 : start + size(r); };
  double p0 = point(rects[0], rg.a), p1 = point(rects[n - 1], rg.b - size(rects[n - 1]));
  std::vector<std::pair<std::string, std::pair<double, double>>> moves;
  for (size_t i = 0; i < n; ++i) {
    double target = p0 + (p1 - p0) * static_cast<double>(i) / static_cast<double>(n - 1);
    double d = target - point(rects[i], span(rects[i]).first);
    moves.push_back({rects[i].id, {axis == 'x' ? d : 0, axis == 'y' ? d : 0}});
  }
  moveBy(moves);
}

void GuiPresetView::spaceEvenly(char axis) {
  std::vector<Frac> rects = selectedRects();
  auto span = [axis](const Frac& r) { return axis == 'x' ? std::make_pair(r.left, r.right) : std::make_pair(r.top, r.bottom); };
  std::stable_sort(rects.begin(), rects.end(), [&](const Frac& a, const Frac& b) { return span(a).first < span(b).first; });
  if (rects.size() < 2 || !preset()) return;
  Range rg = RangeOf(GuidesOf(*preset(), screen_), axis);
  double total = 0;
  for (const Frac& r : rects) total += span(r).second - span(r).first;
  double gap = (rg.b - rg.a - total) / static_cast<double>(rects.size() - 1);
  double cursor = rg.a;
  std::vector<std::pair<std::string, std::pair<double, double>>> moves;
  for (const Frac& r : rects) {
    auto s = span(r);
    double d = cursor - s.first;
    cursor += s.second - s.first + gap;
    moves.push_back({r.id, {axis == 'x' ? d : 0, axis == 'y' ? d : 0}});
  }
  moveBy(moves);
}

void GuiPresetView::nudge(double dx, double dy) {
  std::vector<std::string> live = liveSel();
  if (live.empty() || !preset()) return;
  std::optional<GuiBox> b = boxOf(*preset(), live.back());
  if (!b) return;
  GuiBox nb = *b;
  nb.x = Round3(b->x + dx);
  nb.y = Round3(b->y + dy);
  onChange(live.back(), nb);
}

std::optional<std::pair<double, double>> GuiPresetView::naturalOf(const std::string& rel) {
  UINT w = 0, h = 0;
  if (rel.empty() || !gfx_->imageSize(h_.doc->assetPath(rel), w, h)) return std::nullopt;
  return std::make_pair(Round4(w / W()), Round4(h / H()));
}

bool GuiPresetView::pickGuiImage(std::string& rel, std::optional<GuiBox>* natural) {
  std::vector<std::wstring> files = PickFiles(h_.owner, tx("이미지 추가"), tx("이미지"), kImagePatterns, false);
  if (files.empty()) return false;
  std::wstring err;
  if (!ImportAssetFile(h_.doc->dir(), "gui", files[0], rel, err)) {
    if (h_.toast) h_.toast(err);
    return false;
  }
  {
    std::wstring animErr;
    int frames = RegisterProjectAnimation(h_.doc->dir(), project(), rel, animErr);
    if (frames < 0 && h_.toast) h_.toast(animErr);
    else if (frames > 0 && h_.toast) h_.toast(tx("움직이는 이미지 프레임 {0}개를 준비했습니다.", {std::to_wstring(frames)}));
  }
  if (natural) {
    natural->reset();
    if (auto s = naturalOf(rel)) *natural = GuiBox{0, 0, s->first, s->second};
  }
  return true;
}

void GuiPresetView::addImageLayer() {
  std::vector<std::wstring> files = PickFiles(h_.owner, tx("이미지 추가"), tx("이미지"), kImagePatterns, false);
  if (files.empty()) return;
  std::string rel;
  std::wstring err;
  if (!ImportAssetFile(h_.doc->dir(), "gui", files[0], rel, err)) {
    if (h_.toast) h_.toast(err);
    return;
  }
  {
    std::wstring animErr;
    int frames = RegisterProjectAnimation(h_.doc->dir(), project(), rel, animErr);
    if (frames < 0 && h_.toast) h_.toast(animErr);
    else if (frames > 0 && h_.toast) h_.toast(tx("움직이는 이미지 프레임 {0}개를 준비했습니다.", {std::to_wstring(frames)}));
  }
  UINT nw = 0, nh = 0;
  if (!gfx_->imageSize(h_.doc->assetPath(rel), nw, nh)) {
    if (h_.toast) h_.toast(tx("이미지를 불러올 수 없습니다."));
    return;
  }
  // Its own pixel size, centred on the screen.
  double w = Round4(nw / W()), h = Round4(nh / H());
  Json l = Json::Object();
  std::string id = NewLayerId();
  l.set("id", Json::String(id));
  l.set("kind", Json::String("image"));
  l.set("name", Json::String(Narrow(BaseNameNoExt(files[0]))));
  l.set("filePath", Json::String(rel));
  l.set("visible", Json::Bool(true));
  l.set("x", Json::Number(Round3(0.5 - w / 2)));
  l.set("y", Json::Number(Round3(0.5 - h / 2)));
  l.set("w", Json::Number(w));
  l.set("h", Json::Number(h));
  update([&](Json& p) { if (Json* list = LayersFor(p, screen_)) list->push(l); }, true);
  selectOnly("layer:" + id);
  guideSel_.clear();
}

void GuiPresetView::addAsset(const std::string& kind) {
  if (kind == "image") {
    addImageLayer();
    return;
  }
  Json* p = preset();
  if (!p) return;
  const Json& layers = LayersOf(*p, screen_);
  // New assets start near the centre, nudged so several in a row do not stack exactly.
  double nudgeBy = static_cast<double>(layers.size() % 6) * 0.02;
  int sameKind = 0;
  for (const Json& l : layers.items())
    if (l["kind"].str("image") == kind || (kind == "image" && l["kind"].str().empty())) ++sameKind;
  std::string id = NewLayerId();
  Json l = Json::Object();
  l.set("id", Json::String(id));
  l.set("kind", Json::String(kind));
  l.set("name", Json::String(Narrow(KindLabel(KindOf(kind)) + L" " + std::to_wstring(sameKind + 1))));
  l.set("filePath", Json::String(""));
  l.set("visible", Json::Bool(true));
  auto place = [&](double x, double y, double w, double h) {
    l.set("x", Json::Number(x + nudgeBy));
    l.set("y", Json::Number(y + nudgeBy));
    l.set("w", Json::Number(w));
    l.set("h", Json::Number(h));
  };
  if (kind == "text") {
    l.set("text", Json::String(Narrow(tx("텍스트"))));
    l.set("textSize", Json::Number(28));
    l.set("color", Json::String("#ffffff"));
    place(0.46, 0.47, 0.08, 0.05);
  } else if (kind == "button") {
    l.set("text", Json::String(Narrow(tx("버튼"))));
    l.set("textSize", Json::Number(22));
    l.set("color", Json::String("#cccccc"));
    l.set("hoverColor", Json::String("#ffffff"));
    l.set("action", Json::String("start"));
    l.set("actionArg", Json::String(""));
    place(0.47, 0.47, 0.06, 0.04);
  } else {
    std::vector<PluginScreen> plugins = PluginScreens(project());
    if (plugins.empty()) return;
    l.set("name", Json::String(plugins[0].screen));
    l.set("pluginScreen", Json::String(plugins[0].screen));
    place(0.35, 0.3, 0.3, 0.4);
  }
  update([&](Json& pr) { if (Json* list = LayersFor(pr, screen_)) list->push(l); }, true);
  selectOnly("layer:" + id);
  guideSel_.clear();
}

void GuiPresetView::resetScreen() {
  if (MessageBoxW(h_.owner, tx("이 화면의 배치와 설정을 기본값으로 되돌릴까요?").c_str(), L"RenNode Studio", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
  update(
      [&](Json& p) {
        if (screen_ == "title") {
          Json t = CreateDefaultTitleScreen(p["title"]["titleText"].str());
          t.set("mainMenuBgmId", p["title"]["mainMenuBgmId"]);
          if (p["title"]["mainMenuBgmId"].isNull()) t.erase("mainMenuBgmId");
          p.set("title", t);
        } else if (screen_ == "say") {
          p.set("layout", CreateDefaultUiLayout());
          p.set("quickButtons", CreateDefaultQuickButtons());
          p.set("layers", Json::Array());
        } else if (IsGameMenu(screen_)) {
          if (Json* gm = p.find("gameMenus")) gm->set(screen_, CreateDefaultGameMenu(screen_));
        } else if (Json* list = LayersFor(p, screen_)) {
          *list = Json::Array();
        }
      },
      true);
  sel_.clear();
}

void GuiPresetView::duplicatePreset() {
  Json* p = preset();
  if (!p) return;
  Json copy = *p;
  std::string id = "preset_" + Base36Now();
  copy.set("id", Json::String(id));
  copy.set("name", Json::String(Narrow(tx("{0} (복사본)", {Ws((*p)["name"])}))));
  copy.set("isBuiltinBase", Json::Bool(false));
  project().find("uiPresets")->push(std::move(copy));
  presetId_ = id;
  touched();
}

void GuiPresetView::exportZip() {
  Json* p = preset();
  if (!p) return;
  std::wstring name = Ws((*p)["name"]);
  if (name.empty()) name = L"gui_preset";
  std::wstring safe;
  bool prevBad = false;
  for (wchar_t c : name) {  // /[\\/:*?"<>|]+/g → "_"
    bool bad = wcschr(L"\\/:*?\"<>|", c) != nullptr;
    if (bad && !prevBad) safe += L'_';
    if (!bad) safe += c;
    prevBad = bad;
  }
  std::wstring dest = PickSaveFile(h_.owner, tx("GUI 프리셋 ZIP 저장"), safe + L".zip", L"ZIP", L"*.zip");
  if (dest.empty()) return;
  std::wstring err;
  if (ExportGuiPresetZip(h_.doc->dir(), *p, dest, err)) {
    if (h_.toast) h_.toast(tx("GUI 프리셋을 저장했습니다: {0}", {dest}));
  } else if (h_.toast) {
    h_.toast(err);
  }
}

void GuiPresetView::importZip() {
  std::vector<std::wstring> files = PickFiles(h_.owner, tx("ZIP 가져오기"), L"ZIP", L"*.zip", false);
  if (files.empty()) return;
  Json added;
  std::wstring err;
  if (!ImportGuiPresetZip(project(), h_.doc->dir(), files[0], added, err)) {
    if (h_.toast) h_.toast(err);
    return;
  }
  presetId_ = added["id"].str();
  sel_.clear();
  guideSel_.clear();
  touched();
  if (h_.saveNow) h_.saveNow();
  if (h_.toast) h_.toast(tx("GUI 프리셋 '{0}'을(를) 가져왔습니다.", {Ws(added["name"])}));
}

void GuiPresetView::deletePreset() {
  Json* p = preset();
  Json* list = project().find("uiPresets");
  if (!p || !list || list->size() <= 1) return;
  std::wstring q = tx("'{0}' 프리셋을 삭제할까요?", {Ws((*p)["name"])});
  if (MessageBoxW(h_.owner, q.c_str(), L"RenNode Studio", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
  std::string id = (*p)["id"].str();
  auto& v = list->items();
  v.erase(std::remove_if(v.begin(), v.end(), [&](const Json& u) { return u["id"].str() == id; }), v.end());
  presetId_.clear();
  sel_.clear();
  guideSel_.clear();
  touched();
}

// ---------------------------------------------------------------------------------------------------
// Painting

void GuiPresetView::paint(const RectF& bounds, float mouseX, float mouseY) {
  Gfx& g = *gfx_;
  bounds_ = bounds;
  beginForm(mouseX, mouseY);
  clip_ = bounds;
  g.fillRect(bounds, theme::paper);
  Json* p = preset();
  if (!p) return;
  const Json& st = project()["settings"];
  W_ = st["resolutionWidth"].asNumber() > 0 ? st["resolutionWidth"].asNumber() : 1280;
  H_ = st["resolutionHeight"].asNumber() > 0 ? st["resolutionHeight"].asNumber() : 720;
  std::vector<ScreenTab> tabs = ScreenTabs(project());
  if (!std::any_of(tabs.begin(), tabs.end(), [&](const ScreenTab& t) { return t.id == screen_; })) screen_ = "title";

  RectF list{bounds.x, bounds.y, kListW, bounds.h};
  RectF side{bounds.right() - kSideW, bounds.y, kSideW, bounds.h};
  RectF center{list.right(), bounds.y, side.x - list.right(), bounds.h};
  paintScreenBar({center.x, center.y, center.w, kBarH});
  float th = paintToolbar({center.x, center.y + kBarH, center.w, 0});
  paintCanvas({center.x, center.y + kBarH + th, center.w, center.h - kBarH - th});
  paintPresetList(list);
  paintSide(side);
}

void GuiPresetView::paintPresetList(const RectF& r) {
  Gfx& g = *gfx_;
  clip_ = r;
  g.fillRect(r, theme::paper2);
  g.line(r.right() - 0.5f, r.y, r.right() - 0.5f, r.bottom(), theme::rule);
  Json* cur = preset();
  // header
  g.text(tx("GUI 프리셋"), {r.x + 12, r.y + 12, 120, 26}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  std::wstring dupLabel = tx("복제");
  float dw = g.measure(dupLabel, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 40;
  button({r.right() - 12 - dw, r.y + 12, dw, 26}, dupLabel, Btn::Primary, false, [this] { duplicatePreset(); }, Glyph::Plus, true, 13.0f);
  button({r.x + 12, r.y + 46, r.w - 24, 32}, tx("ZIP 가져오기"), Btn::Ghost, false, [this] { importZip(); }, Glyph::Upload, true);
  float headB = r.y + 90;
  g.line(r.x, headB - 0.5f, r.right() - 1, headB - 0.5f, theme::rule);
  // footer
  float footT = r.bottom() - 60;
  g.line(r.x, footT + 0.5f, r.right() - 1, footT + 0.5f, theme::rule);
  bool isDefault = cur && project()["settings"]["activeUiPresetId"].str() == (*cur)["id"].str();
  button({r.x + 12, footT + 12, r.w - 24, 36}, isDefault ? tx("기본 GUI로 적용됨") : tx("이 프리셋을 기본 GUI로"), isDefault ? Btn::Apricot : Btn::Primary, isDefault,
         [this] {
           Json* p = preset();
           if (!p) return;
           Json* st = project().find("settings");
           if (st) st->set("activeUiPresetId", (*p)["id"]);
           touched();
         },
         Glyph::Check, true);
  // cards
  listBody_ = {r.x, headB, r.w - 1, footT - headB};
  listScroll_ = std::clamp(listScroll_, 0.0f, std::max(0.0f, listContentH_ - listBody_.h));
  clip_ = listBody_;
  g.pushClip(listBody_);
  float y = listBody_.y + 10 - listScroll_;
  std::string activeId = project()["settings"]["activeUiPresetId"].str();
  for (const Json& u : project()["uiPresets"].items()) {
    bool active = cur && u["id"].str() == (*cur)["id"].str();
    bool applied = u["id"].str() == activeId;
    float ch = applied ? 60.0f : 38.0f;
    RectF c{r.x + 10, y, r.w - 21, ch};
    bool hover = c.contains(mouseX_, mouseY_) && listBody_.contains(mouseX_, mouseY_);
    g.fillRound(c, theme::radiusInner, active ? theme::accentSoft : hover ? theme::paper4 : theme::paper3);
    g.strokeRound({c.x + 0.5f, c.y + 0.5f, c.w - 1, c.h - 1}, theme::radiusInner, active ? theme::accent : hover ? theme::ruleStrong : theme::rule);
    g.text(Ws(u["name"]), {c.x + 10, c.y + 10, c.w - 20, 18}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    if (applied) g.text(tx("기본 적용됨"), {c.x + 10, c.y + 32, c.w - 20, 18}, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent);
    std::string id = u["id"].str();
    addHit(c, [this, id] {
      presetId_ = id;
      sel_.clear();
      guideSel_.clear();
    });
    y += ch + 8;
  }
  listContentH_ = y + listScroll_ - listBody_.y + 2;
  g.popClip();
  clip_ = bounds_;
}

void GuiPresetView::paintScreenBar(const RectF& r) {
  Gfx& g = *gfx_;
  clip_ = r;
  g.fillRect(r, theme::paper2);
  g.line(r.x, r.bottom() - 0.5f, r.right(), r.bottom() - 0.5f, theme::rule);
  // zoom controls (right)
  float z = zoom();
  float x = r.right() - 16;
  TextStyle smallLabel{13.0f, DWRITE_FONT_WEIGHT_MEDIUM};
  float w100 = g.measure(L"100%", smallLabel) + 16;
  x -= w100;
  button({x, r.y + 8, w100, 28}, L"100%", Btn::Ghost, false, [this] { zoom_ = 1.0f; }, Glyph::File, false, 13.0f);
  x -= 4 + 28;
  iconButton({x, r.y + 8, 28, 28}, Glyph::Plus, theme::ink2, true, [this] { zoom_ = ClampZoom(zoom() * 1.25f); });
  x -= 48;
  g.text(std::to_wstring(static_cast<int>(std::lround(z * 100))) + L"%", {x, r.y, 48, r.h}, {13.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink2, TextAlign::Center);
  x -= 28;
  iconButton({x, r.y + 8, 28, 28}, Glyph::Minus, theme::ink2, true, [this] { zoom_ = ClampZoom(zoom() / 1.25f); });
  std::wstring fitLabel = tx("맞춤");
  float fw = g.measure(fitLabel, smallLabel) + 38;
  x -= 4 + fw;
  button({x, r.y + 8, fw, 28}, fitLabel, zoom_ ? Btn::Ghost : Btn::Primary, false, [this] { zoom_.reset(); }, Glyph::Maximize, true, 13.0f);
  float tabsRight = x - 12;
  // screen tabs (left)
  RectF tabsClip{r.x, r.y, std::max(0.0f, tabsRight - r.x), r.h};
  clip_ = tabsClip;
  g.pushClip(tabsClip);
  float tx0 = r.x + 16;
  for (const ScreenTab& t : ScreenTabs(project())) {
    std::wstring label = t.plugin ? tx("플러그인: {0}", {t.label}) : t.label;
    float w = g.measure(label, smallLabel) + 20;
    RectF tr{tx0, r.y, w, r.h};
    bool active = t.id == screen_, hover = tr.contains(mouseX_, mouseY_) && tabsClip.contains(mouseX_, mouseY_);
    g.text(label, tr, smallLabel, active ? theme::ink : hover ? theme::ink2 : theme::muted, TextAlign::Center);
    if (active) g.fillRect({tr.x + 6, tr.bottom() - 2, tr.w - 12, 2}, theme::accent);
    // Peer Soft Lock dot on screen tabs when a collaborator is working on that screen
    for (const RemotePeer& rp : remotePeers_) {
      if (rp.tab == "gui" && rp.guiPresetId == presetId_ && rp.guiScreen == t.id) {
        g.fillRound({tr.right() - 9.0f, tr.y + 8.0f, 6.0f, 6.0f}, 3.0f, ParsePeerColorArgb(rp.color, 0xFF));
        break;
      }
    }
    std::string id = t.id;
    addHit(tr, [this, id] {
      screen_ = id;
      sel_.clear();
      guideSel_.clear();
    });
    tx0 += w + 2;
  }
  g.popClip();
  clip_ = bounds_;
}

float GuiPresetView::paintToolbar(const RectF& r) {
  Gfx& g = *gfx_;
  clip_ = {r.x, r.y, r.w, 200};
  float y = r.y + 12;
  float x = r.x + 16;
  std::wstring guide = tx("가이드");
  float gw = g.measure(guide, {13.0f});
  g.text(guide, {x, y, gw + 2, 28}, {13.0f}, theme::muted);
  x += gw + 8;
  TextStyle smallLabel{13.0f, DWRITE_FONT_WEIGHT_MEDIUM};
  std::wstring v = tx("세로"), h = tx("가로");
  float vw = g.measure(v, smallLabel) + 38, hw = g.measure(h, smallLabel) + 38;
  button({x, y, vw, 28}, v, Btn::Ghost, false, [this] { addGuide('x'); }, Glyph::GuideV, true, 13.0f);
  x += vw + 6;
  button({x, y, hw, 28}, h, Btn::Ghost, false, [this] { addGuide('y'); }, Glyph::GuideH, true, 13.0f);
  x += hw + 6;
  bool canDelete = !guideSel_.empty();
  iconButton({x, y, 28, 28}, Glyph::Trash, canDelete ? theme::rose : theme::ink2, canDelete, [this] { deleteGuide(guideSel_); });
  y += 28;
  if (!project()["settings"]["studioUi"].asBool()) {
    // the project exports its own imported screens: studio screen edits do not reach the game
    y += 8;
    std::wstring btn = tx("스튜디오 화면 사용");
    float bw = g.measure(btn, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 24;
    std::wstring msg = tx("이 프로젝트는 가져온 원본 화면(screens.rpy)을 사용 중이라 여기서 바꾼 내용은 게임에 적용되지 않습니다.");
    float textW = r.w - 32 - 24 - bw - 12;
    int lines = std::max(1, g.countLines(msg, textW, {13.0f}, 19));
    float nh = std::max(42.0f, lines * 19.0f + 16);
    RectF box{r.x + 16, y, r.w - 32, nh};
    g.fillRound(box, theme::radiusInner, theme::accent2Soft);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::accent2);
    g.textBlock(msg, {box.x + 12, box.y + (nh - lines * 19.0f) / 2, textW, lines * 19.0f}, {13.0f}, theme::ink, 19, lines);
    button({box.right() - 12 - bw, box.y + (nh - 26) / 2, bw, 26}, btn, Btn::Apricot, false,
           [this] {
             if (Json* st = project().find("settings")) st->set("studioUi", Json::Bool(true));
             touched();
           },
           Glyph::File, false, 12.5f);
    y += nh;
  }
  clip_ = bounds_;
  return y - r.y;
}

void GuiPresetView::paintCanvas(const RectF& r) {
  Gfx& g = *gfx_;
  canvas_ = r;
  overlay_.clear();
  hScroll_ = vScroll_ = RectF{};
  if (r.w <= 0 || r.h <= 0) return;
  g.pushClip(r);
  fit_ = ClampZoom(std::min((r.w - kPad * 2) / static_cast<float>(W()), (r.h - kPad * 2) / static_cast<float>(H())));
  float z = zoom();
  scale_ = z;
  float sw = static_cast<float>(W()) * z, shh = static_cast<float>(H()) * z;
  contentW_ = std::max(r.w, sw + kPad * 2);
  contentH_ = std::max(r.h, shh + kPad * 2);
  if (pendingAnchor_) {
    // keep the point under the cursor in place after a wheel zoom
    scrollX_ = (anchorSl_ + anchorMx_ - kPad) * anchorRatio_ + kPad - anchorMx_;
    scrollY_ = (anchorSt_ + anchorMy_ - kPad) * anchorRatio_ + kPad - anchorMy_;
    pendingAnchor_ = false;
  }
  scrollX_ = std::clamp(scrollX_, 0.0f, contentW_ - r.w);
  scrollY_ = std::clamp(scrollY_, 0.0f, contentH_ - r.h);
  stage_ = {r.x + (contentW_ - sw) / 2 - scrollX_, r.y + (contentH_ - shh) / 2 - scrollY_, sw, shh};
  g.strokeRect({stage_.x - 0.5f, stage_.y - 0.5f, stage_.w + 1, stage_.h + 1}, theme::ruleStrong);
  g.fillRect(stage_, theme::stage);

  Json& proj = project();
  Json* p = preset();
  ProjectDoc* doc = h_.doc;
  ScreenPainter sp(g, proj, [doc](const std::string& rel) { return doc->assetPath(rel); });
  sp.W = static_cast<float>(W());
  sp.H = static_cast<float>(H());
  sp.cssPx = 1 / z;
  sp.edit = true;
  const Json* sample = SampleCharacter(proj);
  ScreenFonts fonts = PreviewFonts(proj, [doc](const std::string& rel) { return doc->assetPath(rel); }, sample);
  std::wstring speaker = sample && !(*sample)["displayName"].str().empty() ? Ws((*sample)["displayName"]) : tx("에일린");
  uint32_t speakerColor = sample ? CssColor((*sample)["nameColor"].str(), 0) : 0;
  g.setTransform(z, stage_.x, stage_.y);
  g.pushClip({0, 0, sp.W, sp.H});
  if (screen_ == "title") {
    sp.title(*p, fonts);
  } else if (screen_ == "say") {
    sp.sceneBackdrop(sample);
    SayContent c;
    c.speaker = speaker;
    c.speakerColor = speakerColor;
    c.dialogue = tx("요소를 드래그해 위치를 정하세요. Shift를 누르면 축이 고정됩니다.");
    if (showChoices_) c.choices = {tx("첫 번째 선택지"), tx("두 번째 선택지")};
    sp.say(*p, fonts, c);
  } else if (IsGameMenu(screen_)) {
    std::function<void()> backdrop;
    if (screen_ == "history")
      backdrop = [&] {
        sp.sceneBackdrop(sample);
        SayContent c;
        c.speaker = speaker;
        c.speakerColor = speakerColor;
        c.dialogue = tx("게임 진행 중인 화면 위에 기록 창이 열립니다.");
        c.quickMenu = false;
        sp.say(*p, fonts, c);
      };
    sp.gameMenu(*p, fonts, screen_, backdrop);
  } else {
    sp.plugin(*p, screen_.substr(7));
  }
  g.popClip();
  g.resetTransform();
  items_ = std::move(sp.items);
  paintStageOverlay();

  // scrollbars when the stage is larger than the view
  if (contentW_ > r.w + 0.5f) {
    float tw = r.w * r.w / contentW_, tx0 = r.x + (r.w - tw) * scrollX_ / (contentW_ - r.w);
    hScroll_ = {tx0, r.bottom() - 9, tw, 7};
    bool hot = drag_ == Drag::ScrollX || hScroll_.contains(mouseX_, mouseY_);
    g.fillRound(hScroll_, 3.5f, hot ? theme::muted : theme::ruleStrong);
  }
  if (contentH_ > r.h + 0.5f) {
    float th = r.h * r.h / contentH_, ty0 = r.y + (r.h - th) * scrollY_ / (contentH_ - r.h);
    vScroll_ = {r.right() - 9, ty0, 7, th};
    bool hot = drag_ == Drag::ScrollY || vScroll_.contains(mouseX_, mouseY_);
    g.fillRound(vScroll_, 3.5f, hot ? theme::muted : theme::ruleStrong);
  }

  // shortcut panel (top-right of the canvas)
  std::vector<std::string> live = liveSel();
  bool hasLayerSel = std::any_of(live.begin(), live.end(), [](const std::string& id) { return id.rfind("layer:", 0) == 0; });
  std::vector<ShortcutGroup> groups = {
      {"편집",
       {{"실행 취소", {L"Ctrl", L"Z"}, [this] { undo(); }, h_.doc->canGuiUndo()},
        {"다시 실행", {L"Ctrl", L"Y"}, [this] { redo(); }, h_.doc->canGuiRedo()},
        {"복사", {L"Ctrl", L"C"}, [this] { cmdCopy(); }, hasLayerSel},
        {"잘라내기", {L"Ctrl", L"X"}, [this] { cmdCut(); }, hasLayerSel},
        {"붙여넣기", {L"Ctrl", L"V"}, [this] { cmdPaste(); }, true},
        {"복제", {L"Ctrl", L"D"}, [this] { cmdDuplicate(); }, hasLayerSel},
        {"삭제", {L"Delete"}, [this] { cmdDelete(); }, hasLayerSel || !guideSel_.empty()}}},
      {"선택·이동",
       {{"전체 선택", {L"Ctrl", L"A"}, [this] { cmdSelectAll(); }, true},
        {"여러 개 선택", {L"Ctrl", tx("클릭")}, nullptr, true},
        {"선택 해제", {L"Esc"}, [this] { deselect(); }, !live.empty() || !guideSel_.empty()},
        {"조금씩 이동", {L"←↑↓→"}, nullptr, true},
        {"크게 이동", {L"Shift", L"←↑↓→"}, nullptr, true},
        {"축 고정 이동", {L"Shift", tx("드래그")}, nullptr, true}}},
  };
  shortcutRect_ = DrawShortcutPanel(g, {r.x, r.y - 2, r.w - 2, r.h}, shortcutsOpen_, groups, overlay_, mouseX_, mouseY_);
  g.popClip();
}

const ScreenItem* GuiPresetView::itemAt(float x, float y) const {
  for (auto it = items_.rbegin(); it != items_.rend(); ++it)
    if (screenRect(it->rect).contains(x, y)) return &*it;
  return nullptr;
}

const ScreenItem* GuiPresetView::itemById(const std::string& id) const {
  for (const ScreenItem& it : items_)
    if (it.id == id) return &it;
  return nullptr;
}

RectF GuiPresetView::handleRect(const ScreenItem& it) const {
  RectF r = screenRect(it.rect);
  return {r.right() - 6, r.bottom() - 6, 12, 12};
}

int GuiPresetView::guideAt(float x, float y) const {
  GuiPresetView* self = const_cast<GuiPresetView*>(this);
  Json* p = self->preset();
  if (!p || !stage_.contains(x, y)) return -1;
  const Json& guides = GuidesOf(*p, screen_);
  for (int i = static_cast<int>(guides.size()) - 1; i >= 0; --i) {
    const Json& gd = guides[static_cast<size_t>(i)];
    double pos = gd["pos"].asNumber();
    if (gd["axis"].str() == "x" ? std::fabs(x - (stage_.x + pos * stage_.w)) <= 4.5 : std::fabs(y - (stage_.y + pos * stage_.h)) <= 4.5) return i;
  }
  return -1;
}

void GuiPresetView::paintStageOverlay() {
  Gfx& g = *gfx_;
  Json* p = preset();
  std::vector<std::string> live = liveSel();
  std::string primary = live.empty() ? "" : live.back();
  auto outset = [](const RectF& r, float d) { return RectF{r.x - d, r.y - d, r.w + 2 * d, r.h + 2 * d}; };
  bool overCanvas = canvas_.contains(mouseX_, mouseY_) && !shortcutRect_.contains(mouseX_, mouseY_);
  const ScreenItem* hot = drag_ == Drag::None && overCanvas && guideAt(mouseX_, mouseY_) < 0 ? itemAt(mouseX_, mouseY_) : nullptr;
  for (const ScreenItem& it : items_) {
    RectF r = screenRect(it.rect);
    bool selected = std::find(live.begin(), live.end(), it.id) != live.end();
    if (selected) {
      g.strokeRect(outset(r, 2.75f), theme::accent, 1.5f, true);
    } else {
      if (it.outlineHint) g.strokeRect(outset(r, 2.5f), 0x2EFFFFFF, 1.0f, true);
      if (hot == &it) g.strokeRect(outset(r, 2.5f), 0x6687C8A7, 1.0f);
    }
  }
  if (const ScreenItem* it = itemById(primary)) {
    RectF r = screenRect(it->rect);
    TextStyle st{11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
    float w = g.measure(it->label, st) + 12;
    RectF tag{r.x, r.y - 20, w, 17};
    g.fillRound(tag, 4, theme::accent);
    g.text(it->label, {tag.x + 6, tag.y, w - 10, tag.h}, st, theme::accentInk);
    if (it->resize != Resize::None) {
      RectF hr = handleRect(*it);
      g.fillRound(hr, 2, theme::accent);
      g.strokeRound({hr.x + 0.5f, hr.y + 0.5f, hr.w - 1, hr.h - 1}, 2, theme::accentInk);
    }
  }
  // Teammate Soft Lock highlights & live cursors on GUI stage
  for (const RemotePeer& rp : remotePeers_) {
    if (rp.tab != "gui" || rp.guiPresetId != presetId_ || rp.guiScreen != screen_) continue;
    if (!rp.guiSelectedId.empty())
      if (const ScreenItem* rit = itemById(rp.guiSelectedId)) DrawPeerEditGlow(g, screenRect(rit->rect), 2.0f, rp.color, rp.displayName());
    if (rp.hasCursor && scale_ > 0.0f) {
      float cx = rp.cursorX, cy = rp.cursorY;
      cursors_.position(rp.userId, PeerCursorSmoother::NowMs(), cx, cy);
      float sx = stage_.x + cx * scale_;
      float sy = stage_.y + cy * scale_;
      if (canvas_.contains(sx, sy)) DrawPeerCursor(g, sx, sy, rp.color, rp.displayName());
    }
  }
  // guides above everything
  if (!p) return;
  for (const Json& gd : GuidesOf(*p, screen_).items()) {
    bool vertical = gd["axis"].str() == "x";
    std::string id = gd["id"].str();
    bool selected = id == guideSel_, reference = id == (vertical ? refX_ : refY_);
    uint32_t color = selected ? theme::accent : theme::accent2;
    float thick = selected || reference ? 2.0f : 1.0f;
    double pos = gd["pos"].asNumber();
    if (vertical) {
      float x = stage_.x + static_cast<float>(pos) * stage_.w;
      if (selected || reference) g.line(x, stage_.y, x, stage_.bottom(), color, thick);
      else g.strokeRect({x, stage_.y, 0, stage_.h}, color, thick, true);
    } else {
      float y = stage_.y + static_cast<float>(pos) * stage_.h;
      if (selected || reference) g.line(stage_.x, y, stage_.right(), y, color, thick);
      else g.strokeRect({stage_.x, y, stage_.w, 0}, color, thick, true);
    }
    if (selected || reference) {
      std::wstring t = std::to_wstring(static_cast<long long>(std::llround(pos * (vertical ? W() : H())))) + L"px";
      TextStyle st{11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true};
      float w = g.measure(t, st) + 12;
      RectF tag = vertical ? RectF{stage_.x + static_cast<float>(pos) * stage_.w + 6.5f, stage_.y + 6, w, 17}
                           : RectF{stage_.x + 6, stage_.y + static_cast<float>(pos) * stage_.h + 6.5f, w, 17};
      g.fillRound(tag, 4, color);
      g.text(t, tag, st, theme::accentInk, TextAlign::Center);
    }
  }
}

// ---------------------------------------------------------------------------------------------------
// Input

void GuiPresetView::zoomAt(float next, float mx, float my) {
  float cur = zoom();
  if (next == cur) return;
  anchorRatio_ = next / cur;
  anchorMx_ = mx;
  anchorMy_ = my;
  anchorSl_ = scrollX_;
  anchorSt_ = scrollY_;
  pendingAnchor_ = true;
  zoom_ = next;
}

bool GuiPresetView::mouseDown(float x, float y, bool ctrl, bool shift) {
  (void)shift;
  if (formMouseDown(x, y)) return true;
  if (!canvas_.contains(x, y) || !preset()) return false;
  for (auto it = overlay_.rbegin(); it != overlay_.rend(); ++it)
    if (it->first.contains(x, y)) {
      auto act = it->second;
      act();
      return true;
    }
  if (shortcutRect_.contains(x, y)) return true;
  if (hScroll_.w > 0 && hScroll_.contains(x, y)) {
    drag_ = Drag::ScrollX;
    downX_ = x;
    dragScroll0_ = scrollX_;
    return true;
  }
  if (vScroll_.h > 0 && vScroll_.contains(x, y)) {
    drag_ = Drag::ScrollY;
    downY_ = y;
    dragScroll0_ = scrollY_;
    return true;
  }
  int gi = guideAt(x, y);
  if (gi >= 0) {
    const Json& gd = GuidesOf(*preset(), screen_)[static_cast<size_t>(gi)];
    guideSel_ = gd["id"].str();
    (gd["axis"].str() == "x" ? refX_ : refY_) = guideSel_;
    drag_ = Drag::Guide;
    dragId_ = guideSel_;
    return true;
  }
  std::vector<std::string> live = liveSel();
  auto begin = [&](const ScreenItem& it, Drag mode) {
    drag_ = mode;
    dragId_ = it.id;
    dragStart_ = it.box;
    dragFrame_ = screenRect(it.frame);
    dragAx_ = it.ax;
    dragResize_ = it.resize;
    downX_ = lastX_ = x;
    downY_ = lastY_ = y;
  };
  if (!live.empty())
    if (const ScreenItem* it = itemById(live.back()))
      if (it->resize != Resize::None && handleRect(*it).contains(x, y)) {
        select(it->id, false);
        begin(*it, Drag::Resize);
        dragStartBoxes_.clear();
        return true;
      }
  if (const ScreenItem* it = itemAt(x, y)) {
    std::string id = it->id;
    if (ctrl) {  // Ctrl+click only changes the selection; it never starts a drag
      select(id, true);
      return true;
    }
    select(id, false);
    h_.doc->breakMerge();
    // the boxes of the selection when the drag starts, so the group moves together
    dragStartBoxes_.clear();
    std::vector<std::string> now = liveSel();
    std::vector<std::string> group = std::find(now.begin(), now.end(), id) != now.end() ? now : std::vector<std::string>{id};
    for (const std::string& gid : group)
      if (auto b = boxOf(*preset(), gid)) dragStartBoxes_[gid] = *b;
    begin(*it, Drag::Move);
    return true;
  }
  deselect();
  return true;
}

void GuiPresetView::applyDrag(float x, float y, bool shift) {
  float dxp = x - downX_, dyp = y - downY_;
  if (dragFrame_.w <= 0 || dragFrame_.h <= 0) return;
  GuiBox box = dragStart_;
  if (drag_ == Drag::Move) {
    if (shift) ConstrainShift(dxp, dyp);
    box.x = Round3(Clamp(dragStart_.x + dxp / dragFrame_.w, -0.2, 1.2));
    box.y = Round3(Clamp(dragStart_.y + dyp / dragFrame_.h, -0.2, 1.2));
    onChange(dragId_, box);
    return;
  }
  double dx = dxp / dragFrame_.w, dy = dyp / dragFrame_.h;
  double denom = 1 - dragAx_;
  if (denom == 0) denom = 1;
  double sw = dragStart_.w.value_or(0.2), sh = dragStart_.h.value_or(0.1);
  double w = Clamp(sw + dx / denom, 0.01, 1.5);
  double ratio = sh / std::max(0.0001, sw);
  if (dragResize_ == Resize::Width) {
    box.w = Round3(w);
  } else if (dragResize_ == Resize::Aspect || (dragResize_ == Resize::Both && shift)) {
    box.w = Round3(w);
    box.h = Round3(w * ratio);
  } else if (dragResize_ == Resize::Both) {
    box.w = Round3(w);
    box.h = Round3(Clamp(sh + dy, 0.01, 1.5));
  } else {
    return;
  }
  onChange(dragId_, box);
}

void GuiPresetView::setRemotePeers(std::vector<RemotePeer> peers) {
  remotePeers_ = std::move(peers);
  double now = PeerCursorSmoother::NowMs();
  cursors_.beginFeed();
  for (const RemotePeer& rp : remotePeers_)
    if (rp.tab == "gui" && rp.hasCursor)
      cursors_.feed(rp.userId, rp.guiPresetId + "|" + rp.guiScreen, rp.cursorX, rp.cursorY, rp.cursorVX, rp.cursorVY, rp.hasVelocity, now);
  cursors_.endFeed();
}

void GuiPresetView::sendPresence(double nowMs, bool stopped) {
  lastPresenceMs_ = nowMs;
  lastSentSel_ = presSel_;
  presPending_ = false;
  float vx = stopped ? 0.0f : pointerVel_.vx(), vy = stopped ? 0.0f : pointerVel_.vy();
  onLocalPresence(presetId_, screen_, presSel_, presX_, presY_, vx, vy, presOver_);
}

void GuiPresetView::flushPresence() {
  if (!onLocalPresence) return;
  double now = PeerCursorSmoother::NowMs();
  if (!presStopped_ && now - pointerVel_.lastMoveMs() >= kPresenceRestMs) {
    pointerVel_.stop();
    presStopped_ = true;
    sendPresence(now, true);
  } else if (presPending_ && now - lastPresenceMs_ >= kPresenceIntervalMs) {
    sendPresence(now, false);
  }
}

bool GuiPresetView::mouseMove(float x, float y, bool shift) {
  if (onLocalPresence && scale_ > 0.0f) {
    double now = PeerCursorSmoother::NowMs();
    std::vector<std::string> live = liveSel();
    presSel_ = live.empty() ? "" : live.back();
    presX_ = (x - stage_.x) / scale_;
    presY_ = (y - stage_.y) / scale_;
    presOver_ = canvas_.contains(x, y);
    pointerVel_.move(presX_, presY_, now);
    presStopped_ = false;
    if (now - lastPresenceMs_ >= kPresenceIntervalMs || presSel_ != lastSentSel_) sendPresence(now, false);
    else presPending_ = true;
  }
  if (Form::capturing()) return formMouseMove(x, y);
  formMouseMove(x, y);
  switch (drag_) {
    case Drag::Move:
    case Drag::Resize:
      lastX_ = x;
      lastY_ = y;
      applyDrag(x, y, shift);
      return true;
    case Drag::Guide: {
      Json* p = preset();
      if (!p || stage_.w <= 0) return true;
      std::string id = dragId_;
      bool vertical = false;
      for (const Json& gd : GuidesOf(*p, screen_).items())
        if (gd["id"].str() == id) vertical = gd["axis"].str() == "x";
      double v = vertical ? (x - stage_.x) / stage_.w : (y - stage_.y) / stage_.h;
      double pos = Round4(Clamp(v, 0, 1));
      update([&](Json& pr) {
        for (Json& gd : GuidesFor(pr, screen_).items())
          if (gd["id"].str() == id) gd.set("pos", Json::Number(pos));
      });
      return true;
    }
    case Drag::ScrollX:
      if (canvas_.w > 0) scrollX_ = dragScroll0_ + (x - downX_) * contentW_ / canvas_.w;
      return true;
    case Drag::ScrollY:
      if (canvas_.h > 0) scrollY_ = dragScroll0_ + (y - downY_) * contentH_ / canvas_.h;
      return true;
    case Drag::None: return true;  // hover states
  }
  return false;
}

bool GuiPresetView::mouseUp(float, float) {
  if (Form::capturing()) return formMouseUp();
  bool was = drag_ != Drag::None;
  drag_ = Drag::None;
  dragStartBoxes_.clear();
  return was;
}

bool GuiPresetView::wheel(float x, float y, float delta, bool horizontal) {
  if (!bounds_.contains(x, y)) return false;
  if (sideBody_.contains(x, y)) {
    if (!horizontal) sideScroll_[static_cast<int>(side_)] = std::max(0.0f, sideScroll_[static_cast<int>(side_)] - delta * 0.8f);
    return true;
  }
  if (listBody_.contains(x, y)) {
    if (!horizontal) listScroll_ = std::max(0.0f, listScroll_ - delta * 0.8f);
    return true;
  }
  if (!canvas_.contains(x, y)) return false;
  if (horizontal) {  // a tilt wheel scrolls sideways instead of zooming
    scrollX_ += delta;
    return true;
  }
  if (delta == 0) return false;
  float cur = zoom();
  float next = ClampZoom(cur * (delta > 0 ? 1.12f : 1 / 1.12f));
  zoomAt(next, x - canvas_.x, y - canvas_.y);
  return true;
}

bool GuiPresetView::key(UINT vk, bool ctrl, bool shift) {
  if (!preset()) return false;
  if (vk == VK_SHIFT) {  // pressing Shift mid-drag re-applies the constraint at once
    if (drag_ == Drag::Move || drag_ == Drag::Resize) {
      applyDrag(lastX_, lastY_, true);
      return true;
    }
    return false;
  }
  if (vk == VK_DELETE || vk == VK_BACK) {
    cmdDelete();
    return true;
  }
  if (vk == VK_ESCAPE) {
    deselect();
    return true;
  }
  if (ctrl) {
    switch (vk) {
      case 'Z': shift ? redo() : undo(); return true;
      case 'Y': redo(); return true;
      case 'C': cmdCopy(); return true;
      case 'X': cmdCut(); return true;
      case 'V': cmdPaste(); return true;
      case 'D': cmdDuplicate(); return true;
      case 'A': cmdSelectAll(); return true;
      default: return false;
    }
  }
  if (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) {
    if (!guideSel_.empty()) {
      // the selected guide moves by 1px (Shift: 10px) along its own axis
      std::string id = guideSel_;
      update([&](Json& p) {
        for (Json& gd : GuidesFor(p, screen_).items()) {
          if (gd["id"].str() != id) continue;
          bool vertical = gd["axis"].str() == "x";
          double step = (shift ? 10.0 : 1.0) / (vertical ? W() : H());
          double d = vertical ? (vk == VK_LEFT ? -step : vk == VK_RIGHT ? step : 0) : (vk == VK_UP ? -step : vk == VK_DOWN ? step : 0);
          if (d != 0) gd.set("pos", Json::Number(Round4(Clamp(gd["pos"].asNumber() + d, 0, 1))));
        }
      });
      return true;
    }
    double step = shift ? 0.02 : 0.002;
    nudge(vk == VK_LEFT ? -step : vk == VK_RIGHT ? step : 0, vk == VK_UP ? -step : vk == VK_DOWN ? step : 0);
    return true;
  }
  return false;
}

bool GuiPresetView::keyUp(UINT vk) {
  if (vk == VK_SHIFT && (drag_ == Drag::Move || drag_ == Drag::Resize)) {
    applyDrag(lastX_, lastY_, false);
    return true;
  }
  return false;
}

LPCWSTR GuiPresetView::cursor(float x, float y) const {
  switch (drag_) {
    case Drag::Move: return IDC_SIZEALL;
    case Drag::Resize: return IDC_SIZENWSE;
    case Drag::Guide: return IDC_SIZEALL;
    case Drag::ScrollX:
    case Drag::ScrollY: return IDC_ARROW;
    case Drag::None: break;
  }
  if (overText(x, y)) return IDC_IBEAM;
  if (overClickable(x, y)) return IDC_HAND;
  if (!canvas_.contains(x, y)) return IDC_ARROW;
  for (const auto& t : overlay_)
    if (t.first.contains(x, y)) return IDC_HAND;
  if (shortcutRect_.contains(x, y)) return IDC_ARROW;
  int gi = guideAt(x, y);
  if (gi >= 0) {
    GuiPresetView* self = const_cast<GuiPresetView*>(this);
    return GuidesOf(*self->preset(), screen_)[static_cast<size_t>(gi)]["axis"].str() == "x" ? IDC_SIZEWE : IDC_SIZENS;
  }
  GuiPresetView* self = const_cast<GuiPresetView*>(this);
  std::vector<std::string> live = self->liveSel();
  if (!live.empty())
    if (const ScreenItem* it = itemById(live.back()))
      if (it->resize != Resize::None && handleRect(*it).contains(x, y)) return IDC_SIZENWSE;
  if (itemAt(x, y)) return IDC_SIZEALL;
  return IDC_ARROW;
}
