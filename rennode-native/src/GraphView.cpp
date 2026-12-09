#include "GraphView.h"

#include <algorithm>
#include <cmath>

#include "App.h"
#include "AssetFiles.h"
#include "CollabDraw.h"
#include "Icons.h"
#include "Js.h"
#include "NodeDefaults.h"
#include "PluginManifest.h"
#include "Shortcuts.h"
#include "Theme.h"
#include "Ui.h"
#include "Utf.h"

namespace {
constexpr float kMinZoom = 0.08f, kMaxZoom = 1.8f, kSnap = 16, kGridGap = 22;
constexpr uint32_t kEdgeDefault = 0xFF696F79, kArrow = 0xFF8B95AD, kDots = 0xFF2A2E36;

// In-app node clipboard (copied nodes and the lines between them), shared by every project.
Json g_clipNodes = Json::Array();
Json g_clipEdges = Json::Array();

std::string Str(const Json& j, const char* k) { return j[k].str(); }
double Num(const Json& j, const char* k) { return j[k].asNumber(); }

// xyflow's bezier control offset (curvature 0.35)
float ControlOffset(float distance) { return distance >= 0 ? 0.5f * distance : 0.35f * 25.0f * std::sqrt(-distance); }

D2D1_POINT_2F BezierAt(D2D1_POINT_2F a, D2D1_POINT_2F c1, D2D1_POINT_2F c2, D2D1_POINT_2F b, float t) {
  float u = 1 - t;
  return D2D1::Point2F(u * u * u * a.x + 3 * u * u * t * c1.x + 3 * u * t * t * c2.x + t * t * t * b.x, u * u * u * a.y + 3 * u * u * t * c1.y + 3 * u * t * t * c2.y + t * t * t * b.y);
}
float SegDist(float px, float py, D2D1_POINT_2F a, D2D1_POINT_2F b) {
  float dx = b.x - a.x, dy = b.y - a.y, len = dx * dx + dy * dy;
  float t = len > 0 ? std::clamp(((px - a.x) * dx + (py - a.y) * dy) / len, 0.0f, 1.0f) : 0;
  float x = a.x + t * dx - px, y = a.y + t * dy - py;
  return std::sqrt(x * x + y * y);
}
uint32_t EdgeColor(const std::string& handle) {
  if (handle == "true") return theme::accent;
  if (handle == "false") return theme::rose;
  if (handle.rfind("opt-", 0) == 0) return theme::accent2;
  return kEdgeDefault;
}

uint32_t MinimapNodeColor(const std::string& type, bool selected) {
  if (selected) return theme::accent;
  if (type == "start" || type == "scriptStart" || type == "plugin") return theme::accent;
  if (type == "choice" || type == "event" || type == "if" || type == "jump" || type == "call" ||
      type == "scriptSwitch" || type == "input" || type == "code") return theme::accent2;
  if (type == "character" || type == "characterMove" || type == "characterAnim" || type == "bg" ||
      type == "bgm" || type == "sfx" || type == "voice" || type == "video") return theme::sky;
  if (type == "end" || type == "cameraEffect" || type == "notify") return theme::rose;
  if (type == "memo") return 0xB08F949D;
  return theme::ink2;
}

bool ParseNodeHexRgb(const std::string& hex, uint32_t& outRgb) {
  if (hex.size() < 7 || hex[0] != '#') return false;
  unsigned r = 0, g = 0, b = 0;
  if (sscanf_s(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b) != 3) return false;
  outRgb = (r << 16) | (g << 8) | b;
  return true;
}

// Partial-overlap marquee rule (Figma/Unreal/Blender/ReactFlow-Partial standard):
// selects a card when at least 20% of the card's area is covered by the drag box (or fully contained).
bool BoxSelectsCard(const RectF& box, const RectF& card) {
  float ix0 = std::max(box.x, card.x);
  float iy0 = std::max(box.y, card.y);
  float ix1 = std::min(box.right(), card.right());
  float iy1 = std::min(box.bottom(), card.bottom());
  if (ix1 <= ix0 || iy1 <= iy0) return false;
  float interArea = (ix1 - ix0) * (iy1 - iy0);
  float cardArea = std::max(1.0f, card.w * card.h);
  return interArea >= cardArea * 0.20f;
}

bool CopyUtf16ToClipboard(const std::wstring& text) {
  if (!OpenClipboard(nullptr)) return false;
  EmptyClipboard();
  size_t bytes = (text.size() + 1) * sizeof(wchar_t);
  HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (hg) {
    if (void* dst = GlobalLock(hg)) {
      std::memcpy(dst, text.c_str(), bytes);
      GlobalUnlock(hg);
    }
    SetClipboardData(CF_UNICODETEXT, hg);
  }
  CloseClipboard();
  return hg != nullptr;
}

uint32_t CodeLineColor(const std::wstring& line) {
  size_t i = line.find_first_not_of(L" \t");
  if (i == std::wstring::npos) return theme::ink2;
  std::wstring_view t(line.data() + i, line.size() - i);
  if (t.rfind(L"#", 0) == 0) return theme::muted;
  if (t.rfind(L"label ", 0) == 0 || t.rfind(L"screen ", 0) == 0 || t.rfind(L"transform ", 0) == 0) return theme::sky;
  static const wchar_t* kKw[] = {L"define ", L"default ", L"init ", L"python:", L"menu:", L"if ", L"elif ",
                                 L"else:", L"jump ", L"call ", L"return", L"scene ", L"show ", L"hide ",
                                 L"play ", L"stop ", L"voice ", L"with ", L"pause ", L"nvl ", L"window "};
  for (const wchar_t* kw : kKw) {
    if (t.rfind(kw, 0) == 0) return theme::accent;
  }
  if (t.find(L'"') != std::wstring_view::npos) return theme::accent2;
  return theme::ink;
}
}  // namespace

// ---------------------------------------------------------------------------------------------------
// Model access

void GraphView::setViewport(float panX, float panY, float zoom) {
  if (!std::isfinite(panX) || !std::isfinite(panY) || !std::isfinite(zoom)) return;
  panX_ = panX;
  panY_ = panY;
  zoom_ = std::clamp(zoom, kMinZoom, kMaxZoom);
  needFit_ = false;
}

void GraphView::setViewMode(ViewMode m) {
  if (viewMode_ == m) return;
  viewMode_ = m;
  if (m != ViewMode::Node) codeDirty_ = true;
  if (onPrefsChanged) onPrefsChanged();
}

void GraphView::setMinimapSize(float w, float h) {
  minimapW_ = std::clamp(w, 132.0f, 420.0f);
  minimapH_ = std::clamp(h, 92.0f, 320.0f);
}

void GraphView::computeRegions() {
  splitVertical_ = false;
  if (viewMode_ == ViewMode::Node) {
    canvasRect_ = bounds_;
    codeRect_ = {};
    splitBarRect_ = {};
  } else if (viewMode_ == ViewMode::Code) {
    canvasRect_ = {};
    codeRect_ = bounds_;
    splitBarRect_ = {};
  } else if (bounds_.w < 440.0f && bounds_.h >= 320.0f) {
    // Narrow center canvas: stack Split view vertically (nodes above, code below) so code lines stay readable.
    splitVertical_ = true;
    float minCanvasH = std::min(200.0f, bounds_.h * 0.42f);
    float maxCanvasH = std::max(minCanvasH, bounds_.h - std::min(180.0f, bounds_.h * 0.42f));
    float ch = std::clamp(bounds_.h * splitRatio_, minCanvasH, maxCanvasH);
    canvasRect_ = {bounds_.x, bounds_.y, bounds_.w, ch};
    splitBarRect_ = {bounds_.x, bounds_.y + ch - 3.0f, bounds_.w, 6.0f};
    codeRect_ = {bounds_.x, bounds_.y + ch, bounds_.w, bounds_.h - ch};
  } else {
    float minCanvas = std::min(260.0f, bounds_.w * 0.45f);
    float maxCanvas = std::max(minCanvas, bounds_.w - std::min(240.0f, bounds_.w * 0.45f));
    float cw = std::clamp(bounds_.w * splitRatio_, minCanvas, maxCanvas);
    canvasRect_ = {bounds_.x, bounds_.y, cw, bounds_.h};
    splitBarRect_ = {bounds_.x + cw - 3.0f, bounds_.y, 6.0f, bounds_.h};
    codeRect_ = {bounds_.x + cw, bounds_.y, bounds_.w - cw, bounds_.h};
  }
}

void GraphView::setScript(const std::string& scriptId) {
  if (scriptId_ == scriptId) return;
  if (!scriptId_.empty() && !needFit_ && onViewportSave) {
    onViewportSave(scriptId_, panX_, panY_, zoom_);
  }
  scriptId_ = scriptId;
  sel_.clear();
  primary_.clear();
  selEdge_.clear();
  codeDirty_ = true;
  codeScrollY_ = 0.0f;
  float px = 0, py = 0, z = 1;
  if (!scriptId_.empty() && onViewportLoad && onViewportLoad(scriptId_, px, py, z)) {
    setViewport(px, py, z);
  } else {
    needFit_ = true;
  }
}

void GraphView::centerOn(const std::string& scriptId, float wx, float wy) {
  if (!doc_ || !doc_->isOpen()) return;
  if (!scriptId.empty()) setScript(scriptId);
  needFit_ = false;
  zoom_ = std::clamp(zoom_, 0.65f, 1.25f);
  panX_ = bounds_.w / 2.0f - wx * zoom_;
  panY_ = bounds_.h / 2.0f - wy * zoom_;
}

void GraphView::focusNode(const std::string& id, bool select) {
  if (!doc_ || !doc_->isOpen()) return;
  Json* n = nodeById(id);
  if (!n) return;
  std::string sid = Str(*n, "scriptId");
  if (!sid.empty() && sid != scriptId_) {
    if (!scriptId_.empty() && !needFit_ && onViewportSave) {
      onViewportSave(scriptId_, panX_, panY_, zoom_);
    }
    scriptId_ = sid;
    needFit_ = false;
    if (!select) {
      sel_.clear();
      primary_.clear();
      selEdge_.clear();
    }
  }
  collect();
  if (select) {
    sel_.clear();
    sel_.insert(id);
    primary_ = id;
    selEdge_.clear();
  }
  if (const Item* it = itemById(id)) {
    needFit_ = false;
    zoom_ = std::clamp(zoom_, 0.65f, 1.25f);
    panX_ = bounds_.w / 2.0f - (it->rect.x + it->rect.w / 2.0f) * zoom_;
    panY_ = bounds_.h / 2.0f - (it->rect.y + it->rect.h / 2.0f) * zoom_;
  }
}

void GraphView::documentReplaced() {
  layouts_.clear();
  sel_.clear();
  primary_.clear();
  selEdge_.clear();
  codeDirty_ = true;
  codeScrollY_ = 0.0f;
  needFit_ = true;
}

void GraphView::changed(bool layoutAffected) {
  if (layoutAffected) layouts_.clear();
  codeDirty_ = true;
  collect();  // node pointers may have moved
  doc_->markDirty();
  if (onChanged) onChanged();
}

const CardLayout& GraphView::layoutOf(Json& node) {
  std::string id = Str(node, "id");
  auto it = layouts_.find(id);
  if (it != layouts_.end()) return it->second;
  return layouts_[id] = LayoutCard(*gfx_, node, doc_->json());
}

void GraphView::collect() {
  items_.clear();
  itemIndex_.clear();
  Json* nodes = doc_->nodes();
  if (!nodes) return;
  for (Json& n : nodes->items()) {
    if (Str(n, "scriptId") != scriptId_) continue;
    const CardLayout& L = layoutOf(n);
    const Json& pos = n["position"];
    RectF r{static_cast<float>(Num(pos, "x")), static_cast<float>(Num(pos, "y")), L.w, L.h};
    itemIndex_[Str(n, "id")] = items_.size();
    items_.push_back({&n, &L, r});
  }
}

size_t GraphView::chapterNodeCount() const { return items_.size(); }

Json* GraphView::nodeById(const std::string& id) {
  Json* nodes = doc_->nodes();
  if (!nodes) return nullptr;
  for (Json& n : nodes->items())
    if (Str(n, "id") == id) return &n;
  return nullptr;
}
Json* GraphView::edgeById(const std::string& id) {
  Json* edges = doc_->edges();
  if (!edges) return nullptr;
  for (Json& e : edges->items())
    if (Str(e, "id") == id) return &e;
  return nullptr;
}
const GraphView::Item* GraphView::itemById(const std::string& id) const {
  auto it = itemIndex_.find(id);
  return it == itemIndex_.end() ? nullptr : &items_[it->second];
}

D2D1_POINT_2F GraphView::sourcePoint(const Item& it, const std::string& handle) const {
  for (const auto& o : it.layout->outputs)
    if (o.handle == handle) return D2D1::Point2F(it.rect.right(), it.rect.y + o.y);
  // a line whose handle no longer exists still starts at the card's right edge
  return D2D1::Point2F(it.rect.right(), it.rect.y + it.rect.h / 2);
}

std::vector<std::string> GraphView::selectedIds() const {
  std::vector<std::string> ids;
  for (const auto& it : items_)
    if (sel_.count(Str(*it.node, "id"))) ids.push_back(Str(*it.node, "id"));
  return ids;
}

// ---------------------------------------------------------------------------------------------------
// Drawing

void GraphView::drawEdge(D2D1_POINT_2F a, D2D1_POINT_2F b, uint32_t color, float width, bool arrow) {
  float off = ControlOffset(b.x - a.x);
  D2D1_POINT_2F c1 = D2D1::Point2F(a.x + off, a.y), c2 = D2D1::Point2F(b.x - off, b.y);
  gfx_->bezier(a, c1, c2, b, color, width);
  if (arrow) {
    // closed arrow at the line's end, along its final direction
    D2D1_POINT_2F p = BezierAt(a, c1, c2, b, 0.97f);
    float dx = b.x - p.x, dy = b.y - p.y, len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) {
      dx = 1;
      dy = 0;
      len = 1;
    }
    dx /= len;
    dy /= len;
    float tipX = b.x - dx * 3, tipY = b.y - dy * 3, s = 9;
    gfx_->polyline({D2D1::Point2F(tipX, tipY), D2D1::Point2F(tipX - dx * s - dy * s * 0.55f, tipY - dy * s + dx * s * 0.55f),
                    D2D1::Point2F(tipX - dx * s + dy * s * 0.55f, tipY - dy * s - dx * s * 0.55f)},
                   kArrow, 1, true, true);
  }
}

void GraphView::refreshCompiledCode() {
  if (!codeDirty_ || !doc_ || !doc_->isOpen()) return;
  codeDirty_ = false;
  CompiledRenpyBundle b = CompileProjectToRenpy(doc_->json());
  codeTabs_.clear();

  // Tab 0: currently active chapter script
  std::wstring curName = L"script.rpy";
  std::string curContent;
  for (const auto& sf : b.scriptFiles) {
    if (sf.scriptId == scriptId_) {
      curName = Widen(sf.fileName);
      curContent = sf.content;
      break;
    }
  }
  if (curContent.empty() && !b.scriptFiles.empty()) {
    curName = Widen(b.scriptFiles[0].fileName);
    curContent = b.scriptFiles[0].content;
  }
  codeTabs_.push_back({curName, curContent});
  codeTabs_.push_back({L"characters", b.charactersRpy});
  codeTabs_.push_back({L"transforms", b.transformsRpy});
  if (b.uiPresetsRpy) codeTabs_.push_back({L"ui", *b.uiPresetsRpy});
  codeTabs_.push_back({L"plugins", b.pluginsRpy});

  if (activeCodeTab_ < 0 || activeCodeTab_ >= static_cast<int>(codeTabs_.size())) activeCodeTab_ = 0;

  codeLines_.clear();
  const std::string& src = codeTabs_[static_cast<size_t>(activeCodeTab_)].content;
  size_t pos = 0;
  while (pos <= src.size()) {
    size_t nl = src.find('\n', pos);
    std::string ln = (nl == std::string::npos) ? src.substr(pos) : src.substr(pos, nl - pos);
    if (!ln.empty() && ln.back() == '\r') ln.pop_back();
    codeLines_.push_back(Widen(ln));
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
}

GraphView::MinimapMap GraphView::computeMinimapMap(const RectF& mm) const {
  MinimapMap m;
  if (mm.w <= 20.0f || mm.h <= 20.0f || canvasRect_.w <= 10.0f || canvasRect_.h <= 10.0f) return m;

  float vx0 = toWorldX(canvasRect_.x);
  float vy0 = toWorldY(canvasRect_.y);
  float vx1 = vx0 + canvasRect_.w / zoom_;
  float vy1 = vy0 + canvasRect_.h / zoom_;

  float x0 = vx0, y0 = vy0, x1 = vx1, y1 = vy1;
  for (const Item& it : items_) {
    x0 = std::min(x0, it.rect.x);
    y0 = std::min(y0, it.rect.y);
    x1 = std::max(x1, it.rect.right());
    y1 = std::max(y1, it.rect.bottom());
  }
  float spanX = std::max(240.0f, x1 - x0);
  float spanY = std::max(160.0f, y1 - y0);
  float padX = std::max(80.0f, spanX * 0.12f);
  float padY = std::max(60.0f, spanY * 0.12f);
  x0 -= padX;
  y0 -= padY;
  x1 += padX;
  y1 += padY;
  float ww = x1 - x0;
  float wh = y1 - y0;

  RectF inner{mm.x + 8.0f, mm.y + 8.0f, mm.w - 16.0f, mm.h - 16.0f};
  float s = std::min(inner.w / ww, inner.h / wh);
  m.wx0 = x0;
  m.wy0 = y0;
  m.scale = s;
  m.ox = inner.x + (inner.w - ww * s) * 0.5f;
  m.oy = inner.y + (inner.h - wh * s) * 0.5f;
  m.valid = true;
  return m;
}

void GraphView::panToMinimapPoint(float x, float y, const MinimapMap& map) {
  if (!map.valid || map.scale <= 0.0f || canvasRect_.w <= 0.0f) return;
  float targetWx = map.wx0 + (x - map.ox) / map.scale;
  float targetWy = map.wy0 + (y - map.oy) / map.scale;
  panX_ = canvasRect_.w * 0.5f - targetWx * zoom_;
  panY_ = canvasRect_.h * 0.5f - targetWy * zoom_;
}

void GraphView::drawModeSwitcher(float x, float y, float maxW) {
  Gfx& g = *gfx_;
  struct Seg {
    ViewMode mode;
    Glyph glyph;
    std::wstring label;
  };
  Seg segs[] = {
      {ViewMode::Node, Glyph::Boxes, tx("노드 보기")},
      {ViewMode::Split, Glyph::Layout, tx("노드 코드 보기")},
      {ViewMode::Code, Glyph::Braces, tx("코드 보기")},
  };
  TextStyle stActive{12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  TextStyle stIdle{12.5f, DWRITE_FONT_WEIGHT_MEDIUM};

  float fullW = 6.0f;
  float segWs[3]{};
  for (int i = 0; i < 3; ++i) {
    segWs[i] = g.measure(segs[i].label, stActive) + 34.0f;
    fullW += segWs[i] + (i ? 2.0f : 0.0f);
  }
  bool compact = (fullW > maxW);
  if (compact) {
    fullW = 6.0f + 3.0f * 32.0f + 4.0f;
    for (int i = 0; i < 3; ++i) segWs[i] = 32.0f;
  }

  modeBarRect_ = {x, y, fullW, 32.0f};
  if (viewMode_ != ViewMode::Code) {
    g.fillRound({modeBarRect_.x, modeBarRect_.y + 2.0f, modeBarRect_.w, modeBarRect_.h}, theme::radiusInner, 0x44000000);
  }
  g.fillRound(modeBarRect_, theme::radiusInner, 0xF2101319);
  g.strokeRound({modeBarRect_.x + 0.5f, modeBarRect_.y + 0.5f, modeBarRect_.w - 1.0f, modeBarRect_.h - 1.0f},
                theme::radiusInner, theme::rule);

  float sx = x + 3.0f;
  int hoveredCompact = -1;
  RectF hoveredCompactRect;
  for (int i = 0; i < 3; ++i) {
    RectF r{sx, y + 3.0f, segWs[i], 26.0f};
    bool on = (viewMode_ == segs[i].mode);
    bool hv = r.contains(curX_, curY_);
    if (on) {
      g.fillRound(r, 6.0f, theme::accentSoft);
      g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f}, 6.0f, 0x5587C8A7);
    } else if (hv) {
      g.fillRound(r, 6.0f, theme::paper3);
    }
    uint32_t ic = on ? theme::accent : hv ? theme::ink2 : theme::muted;
    uint32_t tc = on ? theme::ink : hv ? theme::ink2 : theme::muted;
    if (compact) {
      DrawGlyph(g, segs[i].glyph, r.x + r.w * 0.5f, r.y + r.h * 0.5f, 14.0f, ic);
      if (hv) {
        hoveredCompact = i;
        hoveredCompactRect = r;
      }
    } else {
      DrawGlyph(g, segs[i].glyph, r.x + 15.0f, r.y + r.h * 0.5f, 13.5f, ic);
      g.text(segs[i].label, {r.x + 26.0f, r.y, r.w - 30.0f, r.h}, on ? stActive : stIdle, tc);
    }
    ViewMode targetMode = segs[i].mode;
    overlayButtons_.push_back({r, [this, targetMode] { setViewMode(targetMode); }});
    sx = r.right() + 2.0f;
  }
  if (compact && hoveredCompact >= 0) {
    const std::wstring& tip = segs[hoveredCompact].label;
    float tw = g.measure(tip, {11.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 16.0f;
    RectF tr{std::max(x, hoveredCompactRect.x + hoveredCompactRect.w * 0.5f - tw * 0.5f), modeBarRect_.bottom() + 6.0f, tw, 24.0f};
    g.fillRound({tr.x, tr.y + 2.0f, tr.w, tr.h}, 6.0f, 0x44000000);
    g.fillRound(tr, 6.0f, theme::paper4);
    g.strokeRound({tr.x + 0.5f, tr.y + 0.5f, tr.w - 1.0f, tr.h - 1.0f}, 6.0f, theme::ruleStrong);
    g.text(tip, tr, {11.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink, TextAlign::Center);
  }
}

void GraphView::drawMinimap() {
  minimapRect_ = {};
  minimapResizeRect_ = {};
  if (canvasRect_.w < 220.0f || canvasRect_.h < 180.0f) return;

  Gfx& g = *gfx_;
  float maxW = std::clamp(canvasRect_.w - 92.0f, 132.0f, 420.0f);
  float topFloor = (shortcutPanel_.h > 0.0f && shortcutsOpen_) ? (shortcutPanel_.bottom() + 12.0f) : (canvasRect_.y + 62.0f);
  float availH = canvasRect_.bottom() - 14.0f - topFloor;
  if (availH < 92.0f) {
    // Give the minimap priority at the bottom-right if the shortcut panel is tall on a short window.
    availH = std::clamp(canvasRect_.h - 104.0f, 92.0f, 320.0f);
  }
  float maxH = std::clamp(availH, 92.0f, 320.0f);
  float mw = std::clamp(minimapW_, 132.0f, maxW);
  float mh = std::clamp(minimapH_, 92.0f, maxH);
  minimapRect_ = {canvasRect_.right() - 14.0f - mw, canvasRect_.bottom() - 14.0f - mh, mw, mh};
  minimapResizeRect_ = {minimapRect_.x, minimapRect_.y, 18.0f, 18.0f};

  bool active = (mode_ == Mode::MinimapPan || mode_ == Mode::MinimapResize);
  bool hv = minimapRect_.contains(curX_, curY_);
  bool rHv = minimapResizeRect_.contains(curX_, curY_) || mode_ == Mode::MinimapResize;

  // Frame surface matching RenNode Studio's paper2 + rule token system
  g.fillRound({minimapRect_.x, minimapRect_.y + 2.0f, minimapRect_.w, minimapRect_.h}, 10.0f, 0x44000000);
  g.fillRound(minimapRect_, 10.0f, 0xEC101319);
  g.strokeRound({minimapRect_.x + 0.5f, minimapRect_.y + 0.5f, minimapRect_.w - 1.0f, minimapRect_.h - 1.0f},
                10.0f, active ? theme::accent : hv ? theme::ruleStrong : theme::rule);

  MinimapMap map = (mode_ == Mode::MinimapPan && mmActiveMap_.valid) ? mmActiveMap_ : computeMinimapMap(minimapRect_);
  if (!map.valid) return;

  RectF inner{minimapRect_.x + 4.0f, minimapRect_.y + 4.0f, minimapRect_.w - 8.0f, minimapRect_.h - 8.0f};
  g.pushClip(inner);

  // Subtle connecting edges
  if (Json* edges = doc_->edges()) {
    for (Json& e : edges->items()) {
      const Item* s = itemById(Str(e, "source"));
      const Item* t = itemById(Str(e, "target"));
      if (!s || !t) continue;
      float ax = map.ox + (s->rect.right() - map.wx0) * map.scale;
      float ay = map.oy + (s->rect.y + s->rect.h * 0.5f - map.wy0) * map.scale;
      float bx = map.ox + (t->rect.x - map.wx0) * map.scale;
      float by = map.oy + (t->rect.y + t->rect.h * 0.5f - map.wy0) * map.scale;
      g.line(ax, ay, bx, by, 0x558B95AD, 1.0f);
    }
  }

  // Miniature node cards color-coded by semantic tone
  for (const Item& it : items_) {
    bool sel = isSelected(Str(*it.node, "id"));
    float nx = map.ox + (it.rect.x - map.wx0) * map.scale;
    float ny = map.oy + (it.rect.y - map.wy0) * map.scale;
    float nw = std::max(4.0f, it.rect.w * map.scale);
    float nh = std::max(3.0f, it.rect.h * map.scale);
    RectF nr{nx, ny, nw, nh};
    uint32_t customRgb = 0;
    uint32_t col = (!sel && ParseNodeHexRgb((*it.node)["customColor"].str(), customRgb))
                       ? (0xFF000000u | customRgb)
                       : MinimapNodeColor(Str(*it.node, "type"), sel);
    g.fillRound(nr, std::min(2.0f, nh * 0.35f), col);
    if (sel) g.strokeRound(nr, std::min(2.0f, nh * 0.35f), theme::ink, 1.0f);
  }

  // Current camera viewport box
  float vx = map.ox + (toWorldX(canvasRect_.x) - map.wx0) * map.scale;
  float vy = map.oy + (toWorldY(canvasRect_.y) - map.wy0) * map.scale;
  float vw = (canvasRect_.w / zoom_) * map.scale;
  float vh = (canvasRect_.h / zoom_) * map.scale;
  RectF vr{vx, vy, std::max(8.0f, vw), std::max(6.0f, vh)};
  g.fillRound(vr, 3.0f, theme::accentSoft);
  g.strokeRound(vr, 3.0f, theme::accent, 1.25f);
  g.popClip();

  // Top-left tactile resize corner grip (NW-SE drag handle)
  uint32_t gripCol = rHv ? theme::accent : hv ? theme::muted : theme::faint;
  g.line(minimapRect_.x + 5.0f, minimapRect_.y + 12.0f, minimapRect_.x + 12.0f, minimapRect_.y + 5.0f, gripCol, 1.2f);
  g.line(minimapRect_.x + 5.0f, minimapRect_.y + 8.0f, minimapRect_.x + 8.0f, minimapRect_.y + 5.0f, gripCol, 1.2f);
}

void GraphView::drawCodePanel() {
  if (codeRect_.w <= 20.0f || codeRect_.h <= 20.0f) return;
  refreshCompiledCode();
  Gfx& g = *gfx_;
  g.pushClip(codeRect_);
  g.fillRect(codeRect_, theme::paper);

  // Header strip (48 DIPs tall, paper2 surface)
  const float hdrH = 48.0f;
  RectF hdr{codeRect_.x, codeRect_.y, codeRect_.w, hdrH};
  g.fillRect(hdr, theme::paper2);
  g.line(hdr.x, hdr.bottom() - 0.5f, hdr.right(), hdr.bottom() - 0.5f, theme::rule);

  // In full Code mode, leave space on the left for the pinned top-left mode switcher!
  float tx0 = hdr.x + 12.0f;
  if (viewMode_ == ViewMode::Code) {
    drawModeSwitcher(hdr.x + 14.0f, hdr.y + 8.0f, std::max(108.0f, hdr.w - 220.0f));
    tx0 = modeBarRect_.right() + 12.0f;
  }

  // Right-side Copy button (icon-only when panel is narrow)
  std::wstring copyLbl = tx("복사");
  bool compactCopy = (codeRect_.w < 290.0f);
  float copyW = compactCopy ? 28.0f : (g.measure(copyLbl, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 30.0f);
  RectF copyBtn{hdr.right() - 12.0f - copyW, hdr.y + 10.0f, copyW, 28.0f};
  bool chv = copyBtn.contains(curX_, curY_);
  g.fillRound(copyBtn, 6.0f, chv ? theme::paper4 : theme::paper3);
  g.strokeRound({copyBtn.x + 0.5f, copyBtn.y + 0.5f, copyBtn.w - 1.0f, copyBtn.h - 1.0f}, 6.0f,
                chv ? theme::ruleStrong : theme::rule);
  if (compactCopy) {
    DrawGlyph(g, Glyph::Copy, copyBtn.x + copyBtn.w * 0.5f, copyBtn.y + 14.0f, 13.0f, chv ? theme::ink : theme::ink2);
  } else {
    DrawGlyph(g, Glyph::Copy, copyBtn.x + 13.0f, copyBtn.y + 14.0f, 12.5f, chv ? theme::ink : theme::ink2);
    g.text(copyLbl, {copyBtn.x + 23.0f, copyBtn.y, copyBtn.w - 27.0f, copyBtn.h}, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM},
           chv ? theme::ink : theme::ink2);
  }
  overlayButtons_.push_back({copyBtn, [this] {
    if (activeCodeTab_ >= 0 && activeCodeTab_ < static_cast<int>(codeTabs_.size())) {
      CopyUtf16ToClipboard(Widen(codeTabs_[static_cast<size_t>(activeCodeTab_)].content));
      if (onToast) onToast(tx("Ren'Py 코드를 클립보드에 복사했습니다."));
    }
  }});

  // File tabs (strictly clipped between tx0 and copyBtn)
  float maxTabRight = copyBtn.x - 8.0f;
  if (maxTabRight > tx0 + 24.0f) {
    g.pushClip({tx0, hdr.y, maxTabRight - tx0, hdr.h});
    for (size_t i = 0; i < codeTabs_.size(); ++i) {
      bool active = static_cast<int>(i) == activeCodeTab_;
      TextStyle tst{12.0f, active ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM, i == 0};
      float tw = g.measure(codeTabs_[i].label, tst) + 18.0f;
      if (tx0 + tw > maxTabRight) {
        if (i == 0 && maxTabRight - tx0 >= 56.0f) {
          tw = maxTabRight - tx0;
        } else {
          break;
        }
      }
      RectF tr{tx0, hdr.y + 10.0f, tw, 28.0f};
      bool thv = tr.contains(curX_, curY_);
      if (active) {
        g.fillRound(tr, 6.0f, theme::paper3);
        g.strokeRound({tr.x + 0.5f, tr.y + 0.5f, tr.w - 1.0f, tr.h - 1.0f}, 6.0f, theme::ruleStrong);
      } else if (thv) {
        g.fillRound(tr, 6.0f, 0x18FFFFFF);
      }
      g.text(codeTabs_[i].label, {tr.x + 6.0f, tr.y, std::max(1.0f, tr.w - 12.0f), tr.h}, tst,
             active ? theme::accent : thv ? theme::ink2 : theme::muted, TextAlign::Center);
      int idx = static_cast<int>(i);
      overlayButtons_.push_back({tr, [this, idx] {
        if (activeCodeTab_ != idx) {
          activeCodeTab_ = idx;
          codeDirty_ = true;
          codeScrollY_ = 0.0f;
        }
      }});
      tx0 = tr.right() + 4.0f;
    }
    g.popClip();
  }

  // Code body with line-number gutter + syntax-colored monospace lines
  codeBodyRect_ = {codeRect_.x, hdr.bottom(), codeRect_.w, std::max(1.0f, codeRect_.h - hdrH)};
  const float gutterW = (codeRect_.w < 300.0f) ? 34.0f : 46.0f;
  const float lineH = 20.0f;
  codeContentH_ = static_cast<float>(codeLines_.size()) * lineH + 24.0f;
  codeScrollY_ = std::clamp(codeScrollY_, 0.0f, std::max(0.0f, codeContentH_ - codeBodyRect_.h));

  g.pushClip(codeBodyRect_);
  g.fillRect({codeBodyRect_.x, codeBodyRect_.y, gutterW, codeBodyRect_.h}, 0xFF0C0F14);
  g.line(codeBodyRect_.x + gutterW - 0.5f, codeBodyRect_.y, codeBodyRect_.x + gutterW - 0.5f, codeBodyRect_.bottom(), theme::rule);

  TextStyle monoNum{11.5f, DWRITE_FONT_WEIGHT_NORMAL, true};
  TextStyle monoCode{12.5f, DWRITE_FONT_WEIGHT_NORMAL, true};
  TextStyle monoCodeBold{12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true};

  size_t firstLine = static_cast<size_t>(std::max(0.0f, std::floor((codeScrollY_ - 12.0f) / lineH)));
  float y = codeBodyRect_.y + 12.0f + firstLine * lineH - codeScrollY_;
  const float codePadL = (codeRect_.w < 300.0f) ? 8.0f : 12.0f;
  for (size_t i = firstLine; i < codeLines_.size() && y < codeBodyRect_.bottom(); ++i, y += lineH) {
    std::wstring num = std::to_wstring(i + 1);
    g.text(num, {codeBodyRect_.x + 2.0f, y, gutterW - 8.0f, lineH}, monoNum, theme::faint, TextAlign::Trailing);
    uint32_t col = CodeLineColor(codeLines_[i]);
    g.text(codeLines_[i], {codeBodyRect_.x + gutterW + codePadL, y, std::max(1.0f, codeBodyRect_.w - gutterW - codePadL - 10.0f), lineH},
           (col == theme::sky) ? monoCodeBold : monoCode, col);
  }
  g.popClip();

  if (compactCopy && chv) {
    std::wstring tip = tx("코드 복사");
    float tipW = g.measure(tip, {11.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 16.0f;
    float tipX = std::clamp(copyBtn.right() - tipW, codeRect_.x + 8.0f, codeRect_.right() - tipW - 8.0f);
    RectF tipR{tipX, copyBtn.bottom() + 6.0f, tipW, 24.0f};
    g.fillRound({tipR.x, tipR.y + 2.0f, tipR.w, tipR.h}, 6.0f, 0x44000000);
    g.fillRound(tipR, 6.0f, theme::paper4);
    g.strokeRound({tipR.x + 0.5f, tipR.y + 0.5f, tipR.w - 1.0f, tipR.h - 1.0f}, 6.0f, theme::ruleStrong);
    g.text(tip, tipR, {11.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink, TextAlign::Center);
  }

  if (codeContentH_ > codeBodyRect_.h) {
    float th = std::max(28.0f, codeBodyRect_.h * codeBodyRect_.h / codeContentH_);
    float ty = codeBodyRect_.y + (codeBodyRect_.h - th) * (codeScrollY_ / (codeContentH_ - codeBodyRect_.h));
    g.fillRound({codeBodyRect_.right() - 6.0f, ty + 2.0f, 4.0f, th - 4.0f}, 2.0f, theme::ruleStrong);
  }
  g.popClip();
}

void GraphView::paint() {
  if (!doc_ || !doc_->isOpen()) return;
  computeRegions();
  collect();
  overlayButtons_.clear();
  shortcutPanel_ = {};
  minimapRect_ = {};
  minimapResizeRect_ = {};

  if (needFit_ && canvasRect_.w > 0) {
    fitView();
    needFit_ = false;
  }
  Gfx& g = *gfx_;
  g.pushClip(bounds_);
  g.fillRect(bounds_, theme::paper);

  if (viewMode_ != ViewMode::Code && canvasRect_.w > 0) {
    g.pushClip(canvasRect_);
    g.setTransform(zoom_, canvasRect_.x + panX_, canvasRect_.y + panY_);
    RectF world{toWorldX(canvasRect_.x), toWorldY(canvasRect_.y), canvasRect_.w / zoom_, canvasRect_.h / zoom_};
    if (zoom_ * kGridGap >= 7) g.dotGrid(world, kGridGap, 0.85f, kDots, 0, 0);

    // lines
    Json* edges = doc_->edges();
    if (edges) {
      for (Json& e : edges->items()) {
        const Item* s = itemById(Str(e, "source"));
        const Item* t = itemById(Str(e, "target"));
        if (!s || !t) continue;
        std::string id = Str(e, "id");
        if (mode_ == Mode::Rewire && id == rewireEdge_) continue;
        std::string handle = e["sourceHandle"].str();
        D2D1_POINT_2F a = sourcePoint(*s, handle), b = D2D1::Point2F(t->rect.x, t->rect.y + t->rect.h / 2);
        RectF box{std::min(a.x, b.x) - 200, std::min(a.y, b.y) - 50, std::fabs(b.x - a.x) + 400, std::fabs(b.y - a.y) + 100};
        if (!box.intersects(world)) continue;
        bool selected = id == selEdge_;
        drawEdge(a, b, selected ? theme::ink : EdgeColor(handle), selected ? 3.0f : 2.0f, true);
      }
    }
    // cards (selected ones on top; also preview partial marquee hits while Shift-dragging)
    RectF boxWorld{};
    bool boxPreview = (mode_ == Mode::Box);
    if (boxPreview) {
      float bx0 = toWorldX(std::min(downX_, curX_)), by0 = toWorldY(std::min(downY_, curY_));
      float bx1 = toWorldX(std::max(downX_, curX_)), by1 = toWorldY(std::max(downY_, curY_));
      boxWorld = {bx0, by0, bx1 - bx0, by1 - by0};
    }
    for (int pass = 0; pass < 2; ++pass)
      for (const Item& it : items_) {
        bool selected = isSelected(Str(*it.node, "id")) || (boxPreview && BoxSelectsCard(boxWorld, it.rect));
        if ((pass == 0) == selected || !it.rect.intersects(world)) continue;
        DrawCard(g, *it.node, doc_->json(), *it.layout, it.rect.x, it.rect.y, selected);
      }
    // Teammate Soft Lock highlights around nodes currently selected by collaborators on the same chapter
    for (const RemotePeer& rp : remotePeers_) {
      if (rp.tab != "graph" || rp.scriptId != scriptId_ || rp.selectedNodeId.empty()) continue;
      if (const Item* lockIt = itemById(rp.selectedNodeId)) DrawPeerEditGlow(g, lockIt->rect, 12.0f, rp.color, rp.displayName());
    }
    // node that would receive a line being dragged
    if ((mode_ == Mode::Connect || mode_ == Mode::Rewire) && !hoverTarget_.empty())
      if (const Item* t = itemById(hoverTarget_)) g.strokeRound({t->rect.x - 3, t->rect.y - 3, t->rect.w + 6, t->rect.h + 6}, 14, theme::accent, 2);
    // line being dragged
    if (mode_ == Mode::Connect || mode_ == Mode::Rewire) {
      const Item* s = itemById(linkFrom_);
      if (s) drawEdge(sourcePoint(*s, linkHandle_), D2D1::Point2F(toWorldX(curX_), toWorldY(curY_)), theme::accent, 2.0f, false);
    }
    g.resetTransform();
    // Live teammate cursors + nicknames in screen coordinates
    double nowMs = PeerCursorSmoother::NowMs();
    for (const RemotePeer& rp : remotePeers_) {
      if (rp.tab != "graph" || rp.scriptId != scriptId_ || !rp.hasCursor) continue;
      float cx = rp.cursorX, cy = rp.cursorY;
      cursors_.position(rp.userId, nowMs, cx, cy);
      float sx = canvasRect_.x + panX_ + cx * zoom_;
      float sy = canvasRect_.y + panY_ + cy * zoom_;
      if (sx < canvasRect_.x - 40 || sx > canvasRect_.right() + 40 || sy < canvasRect_.y - 40 || sy > canvasRect_.bottom() + 40) continue;
      DrawPeerCursor(g, sx, sy, rp.color, rp.displayName());
    }
    if (mode_ == Mode::Box) {
      RectF r{std::min(downX_, curX_), std::min(downY_, curY_), std::fabs(curX_ - downX_), std::fabs(curY_ - downY_)};
      g.fillRect(r, theme::accentSoft);
      g.strokeRect(r, theme::accent, 1, true);
    }
    drawOverlay();
    drawMinimap();
    g.popClip();
  }

  if (viewMode_ != ViewMode::Node && codeRect_.w > 0) {
    drawCodePanel();
  }

  // Split divider hairline + hover/drag accent
  if (viewMode_ == ViewMode::Split && splitBarRect_.w > 0 && splitBarRect_.h > 0) {
    bool sHv = (mode_ == Mode::SplitResize) || splitBarRect_.contains(curX_, curY_);
    if (splitVertical_) {
      float sy = canvasRect_.bottom();
      g.fillRect({bounds_.x, sy - (sHv ? 1.0f : 0.5f), bounds_.w, sHv ? 2.0f : 1.0f}, sHv ? theme::accent : theme::rule);
    } else {
      float sx = canvasRect_.right();
      g.fillRect({sx - (sHv ? 1.0f : 0.5f), bounds_.y, sHv ? 2.0f : 1.0f, bounds_.h}, sHv ? theme::accent : theme::rule);
    }
  }

  g.popClip();
}

void GraphView::drawOverlay() {
  Gfx& g = *gfx_;
  // Top-left 3-mode view switcher (aligned on the exact 14px top/left baseline as top-right shortcut panel)
  float rightReserve = (canvasRect_.w >= 320.0f) ? (shortcutsOpen_ ? 272.0f : 122.0f) : 28.0f;
  float switcherMaxW = std::max(108.0f, canvasRect_.w - 28.0f - rightReserve);
  drawModeSwitcher(canvasRect_.x + 14.0f, canvasRect_.y + 14.0f, switcherMaxW);

  // Bottom-left zoom controls + subtle live zoom % indicator
  struct Btn {
    Glyph glyph;
    std::function<void()> act;
  };
  float bx = canvasRect_.x + 14.0f, by = canvasRect_.bottom() - 14.0f - 3.0f * 28.0f;
  RectF frame{bx, by, 28.0f, 3.0f * 28.0f};
  g.fillRound({frame.x, frame.y + 2.0f, frame.w, frame.h}, 8.0f, 0x44000000);
  g.fillRound(frame, 8.0f, 0xF2101319);
  g.strokeRound({frame.x + 0.5f, frame.y + 0.5f, frame.w - 1.0f, frame.h - 1.0f}, 8.0f, theme::rule, 1.0f);
  Btn btns[] = {{Glyph::Plus, [this] { wheel(canvasRect_.x + canvasRect_.w / 2, canvasRect_.y + canvasRect_.h / 2, 131.5f, false); }},
                {Glyph::Close, [this] { wheel(canvasRect_.x + canvasRect_.w / 2, canvasRect_.y + canvasRect_.h / 2, -131.5f, false); }},
                {Glyph::Boxes, [this] { fitView(); }}};
  for (int i = 0; i < 3; ++i) {
    RectF r{bx, by + i * 28.0f, 28.0f, 28.0f};
    bool hv = r.contains(curX_, curY_);
    if (hv) g.fillRound({r.x + 2.0f, r.y + 2.0f, r.w - 4.0f, r.h - 4.0f}, 5.0f, theme::paper3);
    if (i == 1) g.line(r.x + 9.0f, r.y + 14.0f, r.x + 19.0f, r.y + 14.0f, hv ? theme::ink : theme::ink2, 1.6f);  // minus
    else DrawGlyph(g, btns[i].glyph, r.x + 14.0f, r.y + 14.0f, 14.0f, hv ? theme::ink : theme::ink2);
    if (i) g.line(r.x + 4.0f, r.y, r.right() - 4.0f, r.y, theme::rule);
    overlayButtons_.push_back({r, btns[i].act});
  }
  // Compact zoom readout pill right beside bottom of zoom stack (click resets to 100%)
  if (canvasRect_.w > 340.0f) {
    wchar_t zbuf[16];
    swprintf_s(zbuf, L"%d%%", static_cast<int>(std::lround(zoom_ * 100.0f)));
    RectF zr{frame.right() + 6.0f, frame.bottom() - 26.0f, 44.0f, 26.0f};
    bool zhv = zr.contains(curX_, curY_);
    g.fillRound(zr, 7.0f, zhv ? theme::paper3 : 0xEC101319);
    g.strokeRound({zr.x + 0.5f, zr.y + 0.5f, zr.w - 1.0f, zr.h - 1.0f}, 7.0f, zhv ? theme::ruleStrong : theme::rule);
    g.text(zbuf, zr, {11.0f, DWRITE_FONT_WEIGHT_MEDIUM, true}, zhv ? theme::ink : theme::muted, TextAlign::Center);
    overlayButtons_.push_back({zr, [this] {
      float cx = canvasRect_.x + canvasRect_.w * 0.5f, cy = canvasRect_.y + canvasRect_.h * 0.5f;
      float wx = toWorldX(cx), wy = toWorldY(cy);
      zoom_ = 1.0f;
      panX_ = cx - canvasRect_.x - wx * zoom_;
      panY_ = cy - canvasRect_.y - wy * zoom_;
    }});
  }

  // shortcut panel (top-right of node canvas)
  if (canvasRect_.w >= 320.0f) {
    bool hasSel = !sel_.empty() || !primary_.empty();
    std::vector<ShortcutGroup> groups = {
        {"편집",
         {{"실행 취소", {L"Ctrl", L"Z"}, [this] { undo(); }, doc_->canUndo()},
          {"다시 실행", {L"Ctrl", L"Y"}, [this] { redo(); }, doc_->canRedo()},
          {"복사", {L"Ctrl", L"C"}, [this] { copy(); }, hasSel},
          {"잘라내기", {L"Ctrl", L"X"}, [this] { cut(); }, hasSel},
          {"붙여넣기", {L"Ctrl", L"V"}, [this] { paste(); }, g_clipNodes.size() > 0},
          {"복제", {L"Ctrl", L"D"}, [this] { duplicate(); }, !primary_.empty()},
          {"삭제", {L"Delete"}, [this] { deleteSelection(); }, hasSel || !selEdge_.empty()}}},
        {"선택",
         {{"전체 선택", {L"Ctrl", L"A"}, [this] { selectAll(); }, true},
          {"여러 개 선택", {L"Ctrl", tx("클릭")}, nullptr, true},
          {"범위 선택", {L"Shift", tx("드래그")}, nullptr, true}}},
        {"프로젝트", {{"저장", {L"Ctrl", L"S"}, [this] { if (onSave) onSave(); }, true}}},
    };
    shortcutPanel_ = DrawShortcutPanel(g, canvasRect_, shortcutsOpen_, groups, overlayButtons_, curX_, curY_);
  }
}

bool GraphView::overlayClick(float x, float y) {
  for (const auto& b : overlayButtons_)
    if (b.first.contains(x, y)) {
      b.second();
      return true;
    }
  return shortcutPanel_.contains(x, y);
}

// ---------------------------------------------------------------------------------------------------
// Hit testing

GraphView::Hit GraphView::hitTest(float wx, float wy) {
  Hit h;
  const float r = 10.0f / std::max(zoom_, 0.35f);
  for (int i = static_cast<int>(items_.size()) - 1; i >= 0; --i) {
    const Item& it = items_[static_cast<size_t>(i)];
    for (const auto& o : it.layout->outputs)
      if (std::hypot(wx - it.rect.right(), wy - (it.rect.y + o.y)) <= r) return {Hit::Source, it.node, o.handle, nullptr};
    if (it.layout->hasTarget && std::hypot(wx - it.rect.x, wy - (it.rect.y + it.rect.h / 2)) <= r) return {Hit::Target, it.node, "", nullptr};
  }
  for (int pass = 1; pass >= 0; --pass)  // selected cards are drawn on top
    for (int i = static_cast<int>(items_.size()) - 1; i >= 0; --i) {
      const Item& it = items_[static_cast<size_t>(i)];
      if ((pass == 1) != isSelected(Str(*it.node, "id"))) continue;
      if (it.rect.contains(wx, wy)) return {Hit::Node, it.node, "", nullptr};
    }
  Json* edges = doc_->edges();
  if (edges) {
    const float tol = 6.0f / zoom_;
    for (Json& e : edges->items()) {
      const Item* s = itemById(Str(e, "source"));
      const Item* t = itemById(Str(e, "target"));
      if (!s || !t) continue;
      D2D1_POINT_2F a = sourcePoint(*s, e["sourceHandle"].str()), b = D2D1::Point2F(t->rect.x, t->rect.y + t->rect.h / 2);
      float off = ControlOffset(b.x - a.x);
      D2D1_POINT_2F c1 = D2D1::Point2F(a.x + off, a.y), c2 = D2D1::Point2F(b.x - off, b.y);
      D2D1_POINT_2F prev = a;
      for (int k = 1; k <= 24; ++k) {
        D2D1_POINT_2F p = BezierAt(a, c1, c2, b, k / 24.0f);
        if (SegDist(wx, wy, prev, p) <= tol) return {Hit::Edge, nullptr, "", &e};
        prev = p;
      }
    }
  }
  return h;
}

// The node a dragged line would attach to: one under the pointer that takes input lines, or the
// nearest input hole within 28px of the pointer.
Json* GraphView::dropTargetAt(float wx, float wy) {
  for (int i = static_cast<int>(items_.size()) - 1; i >= 0; --i) {
    const Item& it = items_[static_cast<size_t>(i)];
    if (it.layout->hasTarget && it.rect.contains(wx, wy)) return it.node;
  }
  Json* best = nullptr;
  float bestD = 28.0f / zoom_;
  for (const Item& it : items_) {
    if (!it.layout->hasTarget) continue;
    float d = std::hypot(wx - it.rect.x, wy - (it.rect.y + it.rect.h / 2));
    if (d < bestD) {
      bestD = d;
      best = it.node;
    }
  }
  return best;
}

// ---------------------------------------------------------------------------------------------------
// Input

bool GraphView::mouseDown(float x, float y, int button, bool shift, bool ctrl) {
  if (!bounds_.contains(x, y) || !doc_->isOpen()) return false;
  computeRegions();
  collect();
  downX_ = curX_ = x;
  downY_ = curY_ = y;
  moved_ = false;
  if (button == 0 && overlayClick(x, y)) return true;

  // Split view vertical divider drag
  if (button == 0 && viewMode_ == ViewMode::Split && splitBarRect_.contains(x, y)) {
    mode_ = Mode::SplitResize;
    return true;
  }

  // Code panel clicks do not pan or select nodes
  if (viewMode_ == ViewMode::Code || (viewMode_ == ViewMode::Split && codeRect_.contains(x, y))) {
    return false;
  }

  // Minimap top-left corner resize or click/drag navigation
  if (button == 0 && minimapRect_.w > 0.0f && minimapRect_.contains(x, y)) {
    if (minimapResizeRect_.contains(x, y)) {
      mode_ = Mode::MinimapResize;
      mmResizeStartW_ = minimapW_;
      mmResizeStartH_ = minimapH_;
      return true;
    }
    mode_ = Mode::MinimapPan;
    mmActiveMap_ = computeMinimapMap(minimapRect_);
    panToMinimapPoint(x, y, mmActiveMap_);
    return true;
  }

  if (button == 1) {  // middle button always pans
    mode_ = Mode::Pan;
    panStartX_ = panX_;
    panStartY_ = panY_;
    return false;
  }
  if (button != 0) return false;
  float wx = toWorldX(x), wy = toWorldY(y);
  Hit h = hitTest(wx, wy);
  if (h.kind == Hit::Source) {
    mode_ = Mode::Connect;
    linkFrom_ = Str(*h.node, "id");
    linkHandle_ = h.handle;
    return true;
  }
  if (h.kind == Hit::Target) {
    // Pressing a connected input hole picks up its (most recent) incoming line.
    std::string id = Str(*h.node, "id");
    Json* edges = doc_->edges();
    Json* last = nullptr;
    if (edges)
      for (Json& e : edges->items())
        if (Str(e, "target") == id && itemById(Str(e, "source"))) last = &e;
    if (last) {
      mode_ = Mode::Rewire;
      rewireEdge_ = Str(*last, "id");
      linkFrom_ = Str(*last, "source");
      linkHandle_ = (*last)["sourceHandle"].str();
      return true;
    }
    h.kind = Hit::Node;
  }
  if (h.kind == Hit::Node) {
    std::string id = Str(*h.node, "id");
    selEdge_.clear();
    if (shift || ctrl) {
      if (isSelected(id)) {
        sel_.erase(id);
        if (primary_ == id) primary_.clear();
        return true;
      }
      sel_.insert(id);
    } else if (!isSelected(id)) {
      sel_.clear();
      sel_.insert(id);
    }
    primary_ = id;
    mode_ = Mode::Drag;
    dragPushed_ = false;
    dragStart_.clear();
    for (const auto& sid : selectedIds()) {
      const Item* it = itemById(sid);
      if (it && !IsLockedNode(*it->node)) dragStart_[sid] = {it->rect.x, it->rect.y};
    }
    return true;
  }
  if (h.kind == Hit::Edge) {
    selEdge_ = Str(*h.edge, "id");
    sel_.clear();
    primary_.clear();
    return true;
  }
  if (shift) {
    mode_ = Mode::Box;
    boxAdditive_ = ctrl;
    return true;
  }
  mode_ = Mode::Pan;
  panStartX_ = panX_;
  panStartY_ = panY_;
  return false;
}

void GraphView::setRemotePeers(std::vector<RemotePeer> peers) {
  remotePeers_ = std::move(peers);
  double now = PeerCursorSmoother::NowMs();
  cursors_.beginFeed();
  for (const RemotePeer& rp : remotePeers_)
    if (rp.tab == "graph" && rp.hasCursor)
      cursors_.feed(rp.userId, rp.scriptId, rp.cursorX, rp.cursorY, rp.cursorVX, rp.cursorVY, rp.hasVelocity, now);
  cursors_.endFeed();
}

void GraphView::sendPresence(double nowMs, bool stopped) {
  lastPresenceMs_ = nowMs;
  lastSentPrimary_ = primary_;
  presPending_ = false;
  float vx = stopped ? 0.0f : pointerVel_.vx(), vy = stopped ? 0.0f : pointerVel_.vy();
  onLocalPresence(presX_, presY_, vx, vy, presOver_, primary_);
}

void GraphView::flushPresence() {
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

bool GraphView::mouseMove(float x, float y) {
  curX_ = x;
  curY_ = y;
  if (onLocalPresence) {
    double now = PeerCursorSmoother::NowMs();
    presX_ = toWorldX(x);
    presY_ = toWorldY(y);
    presOver_ = canvasRect_.contains(x, y) && viewMode_ != ViewMode::Code;
    pointerVel_.move(presX_, presY_, now);
    presStopped_ = false;
    if (now - lastPresenceMs_ >= kPresenceIntervalMs || primary_ != lastSentPrimary_) sendPresence(now, false);
    else presPending_ = true;
  }
  if (std::hypot(x - downX_, y - downY_) > 3) moved_ = true;
  switch (mode_) {
    case Mode::SplitResize:
      if (splitVertical_) {
        if (bounds_.h > 100.0f) {
          splitRatio_ = std::clamp((y - bounds_.y) / bounds_.h, 0.25f, 0.78f);
          computeRegions();
        }
      } else if (bounds_.w > 100.0f) {
        splitRatio_ = std::clamp((x - bounds_.x) / bounds_.w, 0.25f, 0.80f);
        computeRegions();
      }
      return true;
    case Mode::MinimapResize: {
      float maxW = std::clamp(canvasRect_.w - 68.0f, 132.0f, 420.0f);
      float maxH = std::clamp(canvasRect_.h - 104.0f, 92.0f, 320.0f);
      minimapW_ = std::clamp(mmResizeStartW_ + (downX_ - x), 132.0f, maxW);
      minimapH_ = std::clamp(mmResizeStartH_ + (downY_ - y), 92.0f, maxH);
      return true;
    }
    case Mode::MinimapPan:
      panToMinimapPoint(x, y, mmActiveMap_);
      return true;
    case Mode::Pan:
      panX_ = panStartX_ + (x - downX_);
      panY_ = panStartY_ + (y - downY_);
      return true;
    case Mode::Box: return true;
    case Mode::Drag: {
      if (!moved_ || dragStart_.empty()) return false;
      float dx = (x - downX_) / zoom_, dy = (y - downY_) / zoom_;
      for (const auto& kv : dragStart_) {
        Json* n = nodeById(kv.first);
        Json* pos = n ? n->find("position") : nullptr;
        if (!pos) continue;
        double nx = std::round((kv.second.first + dx) / kSnap) * kSnap;
        double ny = std::round((kv.second.second + dy) / kSnap) * kSnap;
        if (std::fabs((*pos)["x"].asNumber() - nx) < 0.01 && std::fabs((*pos)["y"].asNumber() - ny) < 0.01) continue;
        if (!dragPushed_) {  // one undo step per drag
          doc_->pushHistory();
          dragPushed_ = true;
        }
        pos->set("x", Json::Number(nx));
        pos->set("y", Json::Number(ny));
      }
      doc_->markDirty();
      return true;
    }
    case Mode::Connect:
    case Mode::Rewire: {
      Json* t = dropTargetAt(toWorldX(x), toWorldY(y));
      hoverTarget_ = t ? Str(*t, "id") : "";
      if (hoverTarget_ == linkFrom_) hoverTarget_.clear();
      return true;
    }
    case Mode::None: {
      // hover feedback on the overlay controls
      int hot = -1;
      for (size_t i = 0; i < overlayButtons_.size(); ++i)
        if (overlayButtons_[i].first.contains(x, y)) hot = static_cast<int>(i);
      bool changed = hot != overlayHot_;
      overlayHot_ = hot;
      return changed;
    }
  }
  return false;
}

bool GraphView::mouseUp(float x, float y, int button) {
  (void)button;
  Mode m = mode_;
  mode_ = Mode::None;
  switch (m) {
    case Mode::SplitResize:
      return true;
    case Mode::MinimapResize:
      if (onPrefsChanged) onPrefsChanged();
      return true;
    case Mode::MinimapPan:
      mmActiveMap_.valid = false;
      return true;
    case Mode::Pan:
      if (!moved_ && button == 0) {  // a click on empty canvas clears the selection
        sel_.clear();
        primary_.clear();
        selEdge_.clear();
      }
      return true;
    case Mode::Box: {
      float x0 = toWorldX(std::min(downX_, x)), y0 = toWorldY(std::min(downY_, y));
      float x1 = toWorldX(std::max(downX_, x)), y1 = toWorldY(std::max(downY_, y));
      RectF box{x0, y0, x1 - x0, y1 - y0};
      if (!boxAdditive_) sel_.clear();
      for (const Item& it : items_) {
        if (BoxSelectsCard(box, it.rect)) {
          std::string id = Str(*it.node, "id");
          sel_.insert(id);
          primary_ = id;
        }
      }
      selEdge_.clear();
      if (onLocalPresence) {
        presX_ = toWorldX(x);
        presY_ = toWorldY(y);
        presOver_ = canvasRect_.contains(x, y);
        sendPresence(PeerCursorSmoother::NowMs(), false);
      }
      return true;
    }
    case Mode::Drag:
      if (dragPushed_) changed(false);
      return true;
    case Mode::Connect: {
      Json* t = dropTargetAt(toWorldX(x), toWorldY(y));
      if (t && Str(*t, "id") != linkFrom_) connect(linkFrom_, linkHandle_, Str(*t, "id"));
      hoverTarget_.clear();
      return true;
    }
    case Mode::Rewire: {
      Json* t = dropTargetAt(toWorldX(x), toWorldY(y));
      reconnect(rewireEdge_, t ? Str(*t, "id") : "");
      rewireEdge_.clear();
      hoverTarget_.clear();
      return true;
    }
    case Mode::None: return false;
  }
  return false;
}

bool GraphView::wheel(float x, float y, float delta, bool horizontal) {
  if (!bounds_.contains(x, y)) return false;
  computeRegions();
  if (viewMode_ == ViewMode::Code || (viewMode_ == ViewMode::Split && codeRect_.contains(x, y))) {
    if (!horizontal) {
      codeScrollY_ = std::clamp(codeScrollY_ - delta * 0.65f, 0.0f, std::max(0.0f, codeContentH_ - codeBodyRect_.h));
      return true;
    }
    return false;
  }
  if (horizontal) {  // a horizontal wheel pans sideways instead of zooming
    panX_ -= delta;
    return true;
  }
  float wx = toWorldX(x), wy = toWorldY(y);
  float z = std::clamp(zoom_ * std::pow(2.0f, delta * 0.002f), kMinZoom, kMaxZoom);
  zoom_ = z;
  panX_ = x - canvasRect_.x - wx * zoom_;
  panY_ = y - canvasRect_.y - wy * zoom_;
  return true;
}

bool GraphView::key(UINT vk, bool ctrl, bool shift) {
  if (!doc_->isOpen()) return false;
  collect();
  if (ctrl) {
    switch (vk) {
      case 'Z': shift ? redo() : undo(); return true;
      case 'Y': redo(); return true;
      case 'C': copy(); return true;
      case 'X': cut(); return true;
      case 'V': paste(); return true;
      case 'D': duplicate(); return true;
      case 'A': selectAll(); return true;
      case 'L': if (shift) { autoLayout(); return true; } return false;
      case 'S': if (onSave) onSave(); return true;
      default: return false;
    }
  }
  if (vk == VK_DELETE || vk == VK_BACK) {
    deleteSelection();
    return true;
  }
  if (vk == VK_ESCAPE) {
    sel_.clear();
    primary_.clear();
    selEdge_.clear();
    return true;
  }
  return false;
}

LPCWSTR GraphView::cursor() const {
  switch (mode_) {
    case Mode::SplitResize: return splitVertical_ ? IDC_SIZENS : IDC_SIZEWE;
    case Mode::MinimapResize: return IDC_SIZENWSE;
    case Mode::MinimapPan:
    case Mode::Pan: return IDC_SIZEALL;
    case Mode::Drag: return moved_ ? IDC_SIZEALL : IDC_ARROW;
    case Mode::Connect:
    case Mode::Rewire: return IDC_CROSS;
    default: return IDC_ARROW;
  }
}

LPCWSTR GraphView::hoverCursor(float x, float y) const {
  if (viewMode_ == ViewMode::Split && splitBarRect_.contains(x, y)) return splitVertical_ ? IDC_SIZENS : IDC_SIZEWE;
  if (minimapRect_.w > 0.0f && minimapRect_.contains(x, y)) {
    if (minimapResizeRect_.contains(x, y)) return IDC_SIZENWSE;
    return IDC_HAND;
  }
  for (const auto& b : overlayButtons_)
    if (b.first.contains(x, y)) return IDC_HAND;
  return IDC_ARROW;
}

// ---------------------------------------------------------------------------------------------------
// Commands

void GraphView::connect(const std::string& source, const std::string& handle, const std::string& target) {
  Json* s = nodeById(source);
  Json* t = nodeById(target);
  if (!s || !t) return;
  if (Str(*s, "type") == "memo" || Str(*t, "type") == "memo") return;
  // Flow between chapters goes through jump/call nodes so each chapter file stays self-contained.
  if (Str(*s, "scriptId") != Str(*t, "scriptId")) return;
  doc_->pushHistory();
  Json* edges = doc_->edges();
  Json kept = Json::Array();
  for (Json& e : edges->items())
    if (!(Str(e, "source") == source && e["sourceHandle"].str() == handle)) kept.push(e);
  std::string stamp = Base36Now();
  Json e = Json::Object();
  e.set("id", Json::String("e_" + source + "_" + (handle.empty() ? "out" : handle) + "_" + target + "_" + stamp.substr(stamp.size() - 3)));
  e.set("source", Json::String(source));
  e.set("sourceHandle", handle.empty() ? Json() : Json::String(handle));
  e.set("target", Json::String(target));
  e.set("targetHandle", Json());
  kept.push(e);
  *edges = std::move(kept);
  changed(false);
}

void GraphView::reconnect(const std::string& edgeId, const std::string& newTarget) {
  Json* edge = edgeById(edgeId);
  if (!edge) return;
  Json* src = nodeById(Str(*edge, "source"));
  Json* tgt = newTarget.empty() ? nullptr : nodeById(newTarget);
  if (tgt && (Str(*tgt, "id") == Str(*edge, "target") || Str(*tgt, "type") == "memo" || IsLockedNode(*tgt) || !src || Str(*tgt, "scriptId") != Str(*src, "scriptId"))) return;
  doc_->pushHistory();
  if (tgt) {
    edge->set("target", Json::String(newTarget));
    edge->set("targetHandle", Json());
  } else {
    Json* edges = doc_->edges();
    Json kept = Json::Array();
    for (Json& e : edges->items())
      if (Str(e, "id") != edgeId) kept.push(e);
    *edges = std::move(kept);
  }
  changed(false);
}

void GraphView::deleteSelection() {
  if (!selEdge_.empty()) {
    Json* edges = doc_->edges();
    doc_->pushHistory("remove");
    Json kept = Json::Array();
    for (Json& e : edges->items())
      if (Str(e, "id") != selEdge_) kept.push(e);
    *edges = std::move(kept);
    selEdge_.clear();
    changed(false);
    return;
  }
  std::unordered_set<std::string> doomed;
  for (const auto& id : selectedIds()) {
    Json* n = nodeById(id);
    if (n && !IsLockedNode(*n)) doomed.insert(id);
  }
  if (doomed.empty()) return;
  doc_->pushHistory("remove");
  Json keptNodes = Json::Array(), keptEdges = Json::Array();
  for (Json& n : doc_->nodes()->items())
    if (!doomed.count(Str(n, "id"))) keptNodes.push(n);
  for (Json& e : doc_->edges()->items())
    if (!doomed.count(Str(e, "source")) && !doomed.count(Str(e, "target"))) keptEdges.push(e);
  *doc_->nodes() = std::move(keptNodes);
  *doc_->edges() = std::move(keptEdges);
  for (const auto& id : doomed) sel_.erase(id);
  if (doomed.count(primary_)) primary_.clear();
  changed(true);
}

void GraphView::copy() {
  std::unordered_set<std::string> kept;
  Json nodes = Json::Array(), edges = Json::Array();
  for (const auto& id : selectedIds().empty() && !primary_.empty() ? std::vector<std::string>{primary_} : selectedIds()) {
    Json* n = nodeById(id);
    if (!n || IsLockedNode(*n)) continue;
    nodes.push(*n);
    kept.insert(id);
  }
  if (!nodes.size()) return;
  for (Json& e : doc_->edges()->items())
    if (kept.count(Str(e, "source")) && kept.count(Str(e, "target"))) edges.push(e);
  g_clipNodes = std::move(nodes);
  g_clipEdges = std::move(edges);
  if (onToast) onToast(tx("노드 {0}개를 복사했습니다.", {std::to_wstring(g_clipNodes.size())}));
}

void GraphView::cut() {
  copy();
  if (!g_clipNodes.size()) return;
  std::unordered_set<std::string> doomed;
  for (const Json& n : g_clipNodes.items()) doomed.insert(Str(n, "id"));
  doc_->pushHistory();
  Json keptNodes = Json::Array(), keptEdges = Json::Array();
  for (Json& n : doc_->nodes()->items())
    if (!doomed.count(Str(n, "id"))) keptNodes.push(n);
  for (Json& e : doc_->edges()->items())
    if (!doomed.count(Str(e, "source")) && !doomed.count(Str(e, "target"))) keptEdges.push(e);
  *doc_->nodes() = std::move(keptNodes);
  *doc_->edges() = std::move(keptEdges);
  sel_.clear();
  primary_.clear();
  changed(true);
  if (onToast) onToast(tx("노드 {0}개를 잘라냈습니다.", {std::to_wstring(g_clipNodes.size())}));
}

void GraphView::paste() {
  if (!g_clipNodes.size()) return;
  doc_->pushHistory();
  std::string stamp = Base36Now();
  std::unordered_map<std::string, std::string> idMap;
  size_t i = 0;
  for (const Json& n : g_clipNodes.items()) idMap[Str(n, "id")] = "n_" + Str(n, "type") + "_" + stamp + std::to_string(i++);
  Json pasted = Json::Array();
  sel_.clear();
  for (const Json& n : g_clipNodes.items()) {
    Json copyNode = n;
    copyNode.set("id", Json::String(idMap[Str(n, "id")]));
    copyNode.set("scriptId", Json::String(scriptId_));
    Json pos = Json::Object();
    pos.set("x", Json::Number(Num(n["position"], "x") + 48));
    pos.set("y", Json::Number(Num(n["position"], "y") + 48));
    copyNode.set("position", pos);
    copyNode.erase("selected");
    doc_->nodes()->push(copyNode);
    sel_.insert(Str(copyNode, "id"));
    pasted.push(copyNode);
  }
  Json newEdges = Json::Array();
  i = 0;
  for (const Json& e : g_clipEdges.items()) {
    Json copyEdge = e;
    copyEdge.set("id", Json::String("e_paste_" + stamp + std::to_string(i++)));
    copyEdge.set("source", Json::String(idMap[Str(e, "source")]));
    copyEdge.set("target", Json::String(idMap[Str(e, "target")]));
    doc_->edges()->push(copyEdge);
    newEdges.push(copyEdge);
  }
  // Pasting again offsets once more instead of stacking copies on the same spot.
  g_clipNodes = std::move(pasted);
  g_clipEdges = std::move(newEdges);
  primary_ = g_clipNodes.size() ? Str(g_clipNodes[0], "id") : "";
  changed(true);
}

void GraphView::duplicate() {
  Json* orig = primary_.empty() ? nullptr : nodeById(primary_);
  if (!orig || IsLockedNode(*orig)) return;
  doc_->pushHistory();
  std::string newId = "n_" + Str(*orig, "type") + "_" + Base36Now() + RandomBase36(3);
  Json copyNode = Json::Object();
  copyNode.set("id", Json::String(newId));
  copyNode.set("type", (*orig)["type"]);
  Json pos = Json::Object();
  pos.set("x", Json::Number(Num((*orig)["position"], "x") + 48));
  pos.set("y", Json::Number(Num((*orig)["position"], "y") + 48));
  copyNode.set("position", pos);
  copyNode.set("data", (*orig)["data"]);
  copyNode.set("scriptId", (*orig)["scriptId"]);
  doc_->nodes()->push(copyNode);
  sel_.clear();
  sel_.insert(newId);
  primary_ = newId;
  changed(true);
  if (onToast) onToast(tx("노드가 복제되었습니다."));
}

void GraphView::selectAll() {
  for (const Item& it : items_) sel_.insert(Str(*it.node, "id"));
}

bool GraphView::rightClick(float x, float y, HWND owner, Popup& popup) {
  if (!bounds_.contains(x, y) || !doc_ || !doc_->isOpen()) return false;
  computeRegions();
  collect();
  if (viewMode_ == ViewMode::Code || (viewMode_ == ViewMode::Split && codeRect_.contains(x, y))) return false;
  if (minimapRect_.w > 0.0f && minimapRect_.contains(x, y)) return false;

  float wx = toWorldX(x), wy = toWorldY(y);
  Hit h = hitTest(wx, wy);
  std::vector<PopupItem> items;
  std::vector<std::function<void()>> acts;

  if (h.kind == Hit::Node && h.node) {
    std::string id = Str(*h.node, "id");
    if (!isSelected(id)) selectOnly(id);
    else primary_ = id;
    selEdge_.clear();

    std::vector<std::string> ids = selectedIds();
    if (ids.empty()) ids.push_back(id);
    bool anyUnlocked = false;
    bool hasCustomColor = false;
    std::string seedColor;
    for (const auto& sid : ids) {
      if (Json* n = nodeById(sid)) {
        if (!IsLockedNode(*n)) anyUnlocked = true;
        std::string cc = (*n)["customColor"].str();
        if (!cc.empty()) {
          hasCustomColor = true;
          if (seedColor.empty()) seedColor = cc;
        }
      }
    }
    std::string nodeType = Str(*h.node, "type");

    items.push_back({tx("복사"), L"Ctrl+C", false});
    acts.push_back([this] { copy(); });

    if (anyUnlocked) {
      items.push_back({tx("잘라내기"), L"Ctrl+X", false});
      acts.push_back([this] { cut(); });

      items.push_back({tx("복제"), L"Ctrl+D", false});
      acts.push_back([this] { duplicate(); });
    }

    items.push_back({tx("노드 색상 변경..."), seedColor.empty() ? L"" : Widen(seedColor), false});
    acts.push_back([this, owner, ids, seedColor] {
      std::string picked;
      if (!PickColor(owner, seedColor.empty() ? "#87c8a7" : seedColor, picked)) return;
      doc_->pushHistory();
      for (const auto& sid : ids) {
        if (Json* n = nodeById(sid)) n->set("customColor", Json::String(picked));
      }
      changed(false);
    });

    if (hasCustomColor) {
      items.push_back({tx("기본 색상으로 되돌리기"), L"", false});
      acts.push_back([this, ids] {
        doc_->pushHistory();
        for (const auto& sid : ids) {
          if (Json* n = nodeById(sid)) n->erase("customColor");
        }
        changed(false);
      });
    }

    if (onPlayFromNode && nodeType != "memo") {
      items.push_back({tx("이 노드부터 플레이테스트"), L"", false});
      acts.push_back([this, id] { onPlayFromNode(id); });
    }

    if (anyUnlocked) {
      items.push_back({tx("삭제"), L"Delete", false});
      acts.push_back([this] { deleteSelection(); });
    }
  } else if (h.kind == Hit::Edge && h.edge) {
    selEdge_ = Str(*h.edge, "id");
    sel_.clear();
    primary_.clear();
    items.push_back({tx("연결선 삭제"), L"Delete", false});
    acts.push_back([this] { deleteSelection(); });
  } else {
    if (g_clipNodes.size() > 0) {
      items.push_back({tx("붙여넣기"), L"Ctrl+V", false});
      acts.push_back([this] { paste(); });
    }
    items.push_back({tx("노드 자동 정렬"), L"Ctrl+Shift+L", false});
    acts.push_back([this] { autoLayout(); });
    items.push_back({tx("전체 선택"), L"Ctrl+A", false});
    acts.push_back([this] { selectAll(); });
    items.push_back({tx("화면에 맞추기"), L"", false});
    acts.push_back([this] { fitView(); });
  }

  if (items.empty()) return false;
  popup.open({x, y, 1, 1}, items, [acts](int idx) {
    if (idx >= 0 && idx < static_cast<int>(acts.size()) && acts[static_cast<size_t>(idx)]) acts[static_cast<size_t>(idx)]();
  }, 228.0f);
  return true;
}

void GraphView::autoLayout() {
  if (!doc_ || !doc_->isOpen()) return;
  collect();
  if (items_.empty()) return;

  // When 2+ nodes are selected, lay out just the selected set anchored at its current top-left;
  // otherwise lay out all nodes in the current chapter.
  bool subsetMode = (sel_.size() >= 2);
  std::vector<const Item*> flowItems;
  std::vector<const Item*> memoItems;
  std::unordered_set<std::string> targetSet;
  float anchorX = 128.0f, anchorY = 128.0f;
  if (subsetMode) {
    anchorX = 1e9f;
    anchorY = 1e9f;
  }
  for (const Item& it : items_) {
    std::string id = Str(*it.node, "id");
    if (subsetMode && !isSelected(id)) continue;
    if (subsetMode) {
      anchorX = std::min(anchorX, it.rect.x);
      anchorY = std::min(anchorY, it.rect.y);
    }
    if (Str(*it.node, "type") == "memo") memoItems.push_back(&it);
    else {
      flowItems.push_back(&it);
      targetSet.insert(id);
    }
  }
  if (flowItems.empty() && memoItems.empty()) return;

  // Build adjacency & handle ordering for outgoing edges within targetSet
  struct OutEdge {
    std::string target;
    float handleY;
  };
  std::unordered_map<std::string, std::vector<OutEdge>> outAdj;
  std::unordered_map<std::string, std::vector<std::string>> inAdj;
  if (Json* edges = doc_->edges()) {
    for (Json& e : edges->items()) {
      std::string s = Str(e, "source"), t = Str(e, "target");
      if (!targetSet.count(s) || !targetSet.count(t) || s == t) continue;
      float hy = 0.0f;
      if (const Item* si = itemById(s)) {
        std::string hdl = e["sourceHandle"].str();
        for (const auto& o : si->layout->outputs)
          if (o.handle == hdl) {
            hy = o.y;
            break;
          }
      }
      outAdj[s].push_back({t, hy});
      inAdj[t].push_back(s);
    }
  }
  for (auto& kv : outAdj) {
    std::sort(kv.second.begin(), kv.second.end(), [](const OutEdge& a, const OutEdge& b) { return a.handleY < b.handleY; });
  }

  // Pick ordered roots: entry/start/scriptStart first, then in-degree 0 nodes, then remaining components
  std::vector<std::string> roots;
  auto pushRoot = [&](const std::string& id) {
    if (std::find(roots.begin(), roots.end(), id) == roots.end()) roots.push_back(id);
  };
  for (const Item* it : flowItems) {
    std::string t = Str(*it->node, "type");
    if (t == "start" || t == "scriptStart") pushRoot(Str(*it->node, "id"));
  }
  for (const Item* it : flowItems) {
    std::string id = Str(*it->node, "id");
    if (inAdj[id].empty()) pushRoot(id);
  }
  // Sort remaining nodes left-to-right for deterministic component seeding
  std::vector<const Item*> sortedFlow = flowItems;
  std::sort(sortedFlow.begin(), sortedFlow.end(), [](const Item* a, const Item* b) {
    return (a->rect.x != b->rect.x) ? (a->rect.x < b->rect.x) : (a->rect.y < b->rect.y);
  });
  for (const Item* it : sortedFlow) pushRoot(Str(*it->node, "id"));

  // Cycle-safe DFS to break back-edges and assign longest-path layer columns
  std::unordered_map<std::string, int> color;  // 0 unvisited, 1 on-stack, 2 done
  std::unordered_map<std::string, std::vector<std::string>> dagOut;
  std::unordered_map<std::string, std::vector<std::string>> dagIn;
  std::vector<std::string> topoRev;
  std::function<void(const std::string&)> dfs = [&](const std::string& u) {
    color[u] = 1;
    for (const auto& oe : outAdj[u]) {
      if (color[oe.target] == 1) continue;  // break cycle back-edge
      dagOut[u].push_back(oe.target);
      dagIn[oe.target].push_back(u);
      if (color[oe.target] == 0) dfs(oe.target);
    }
    color[u] = 2;
    topoRev.push_back(u);
  };
  for (const std::string& r : roots)
    if (color[r] == 0) dfs(r);
  std::reverse(topoRev.begin(), topoRev.end());

  std::unordered_map<std::string, int> layer;
  int maxLayer = 0;
  for (const std::string& u : topoRev) {
    int lv = 0;
    for (const std::string& p : dagIn[u]) lv = std::max(lv, layer[p] + 1);
    layer[u] = lv;
    maxLayer = std::max(maxLayer, lv);
  }

  std::vector<std::vector<std::string>> cols(static_cast<size_t>(maxLayer + 1));
  for (const std::string& u : topoRev) cols[static_cast<size_t>(layer[u])].push_back(u);

  // Order each column by barycenter of parents' vertical order + outgoing handle slot
  std::unordered_map<std::string, float> orderRank;
  for (size_t i = 0; i < cols[0].size(); ++i) orderRank[cols[0][i]] = static_cast<float>(i);
  for (size_t c = 1; c < cols.size(); ++c) {
    std::unordered_map<std::string, float> score;
    for (const std::string& u : cols[c]) {
      float sum = 0.0f;
      int cnt = 0;
      for (const std::string& p : dagIn[u]) {
        float base = orderRank.count(p) ? orderRank[p] : 0.0f;
        // Tie-break siblings by their parent's outgoing handle order
        int slot = 0;
        const auto& outs = outAdj[p];
        for (size_t k = 0; k < outs.size(); ++k)
          if (outs[k].target == u) {
            slot = static_cast<int>(k);
            break;
          }
        sum += base + slot * 0.08f;
        ++cnt;
      }
      score[u] = cnt > 0 ? (sum / static_cast<float>(cnt)) : 9999.0f;
    }
    std::stable_sort(cols[c].begin(), cols[c].end(), [&](const std::string& a, const std::string& b) {
      return score[a] < score[b];
    });
    for (size_t i = 0; i < cols[c].size(); ++i) orderRank[cols[c][i]] = static_cast<float>(i);
  }

  const float colGap = 96.0f;
  const float rowGap = 36.0f;
  float curX = std::round(anchorX / kSnap) * kSnap;
  float flowTopY = std::round(anchorY / kSnap) * kSnap;

  doc_->pushHistory();
  size_t movedCount = 0;

  // Lay out memo nodes cleanly in a row above the flow if arranging the full chapter
  if (!memoItems.empty()) {
    float mx = curX;
    float maxMemoH = 0.0f;
    for (const Item* mi : memoItems) maxMemoH = std::max(maxMemoH, mi->rect.h);
    float memoY = std::round(anchorY / kSnap) * kSnap;
    for (const Item* mi : memoItems) {
      if (Json* n = nodeById(Str(*mi->node, "id"))) {
        if (Json* pos = n->find("position")) {
          pos->set("x", Json::Number(std::round(mx / kSnap) * kSnap));
          pos->set("y", Json::Number(memoY));
          ++movedCount;
        }
      }
      mx += mi->rect.w + 28.0f;
    }
    flowTopY = std::round((memoY + maxMemoH + 48.0f) / kSnap) * kSnap;
  }

  for (size_t c = 0; c < cols.size(); ++c) {
    float maxW = 240.0f;
    float cy = flowTopY;
    for (const std::string& id : cols[c]) {
      const Item* it = itemById(id);
      if (!it) continue;
      maxW = std::max(maxW, it->rect.w);
      if (Json* n = nodeById(id)) {
        if (Json* pos = n->find("position")) {
          pos->set("x", Json::Number(std::round(curX / kSnap) * kSnap));
          pos->set("y", Json::Number(std::round(cy / kSnap) * kSnap));
          ++movedCount;
        }
      }
      cy += it->rect.h + rowGap;
    }
    curX += maxW + colGap;
  }

  changed(false);
  if (!subsetMode) fitView();
  if (onToast) onToast(tx("노드 {0}개를 자동 정렬했습니다.", {std::to_wstring(movedCount)}));
}

void GraphView::undo() {
  if (doc_->undo()) {
    layouts_.clear();
    codeDirty_ = true;
    collect();
    if (onChanged) onChanged();
  }
}
void GraphView::redo() {
  if (doc_->redo()) {
    layouts_.clear();
    codeDirty_ = true;
    collect();
    if (onChanged) onChanged();
  }
}

void GraphView::fitView() {
  computeRegions();
  collect();
  float vw = canvasRect_.w > 0 ? canvasRect_.w : bounds_.w;
  float vh = canvasRect_.h > 0 ? canvasRect_.h : bounds_.h;
  if (items_.empty() || vw <= 0) {
    zoom_ = 1;
    panX_ = 80;
    panY_ = 80;
    return;
  }
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (const Item& it : items_) {
    x0 = std::min(x0, it.rect.x);
    y0 = std::min(y0, it.rect.y);
    x1 = std::max(x1, it.rect.right());
    y1 = std::max(y1, it.rect.bottom());
  }
  const float padding = 0.2f;  // fitViewOptions={{ padding: 0.2, maxZoom: 1 }}
  float bw = x1 - x0, bh = y1 - y0;
  float z = std::min(vw / (bw * (1 + padding)), vh / (bh * (1 + padding)));
  zoom_ = std::clamp(z, kMinZoom, 1.0f);
  panX_ = vw / 2 - (x0 + bw / 2) * zoom_;
  panY_ = vh / 2 - (y0 + bh / 2) * zoom_;
}

std::string GraphView::addNode(const std::string& type, const D2D1_POINT_2F* worldPos, bool autoLink) {
  if (!doc_->isOpen() || scriptId_.empty()) return "";
  collect();
  doc_->pushHistory();
  std::string pid, pnid;
  bool isPluginNode = ParsePluginPaletteType(type, pid, pnid);
  std::string storedType = isPluginNode ? "plugin" : type;
  std::string id = "n_" + storedType + "_" + Base36Now() + RandomBase36(3);
  Json* selected = primary_.empty() ? nullptr : nodeById(primary_);
  if (selected && Str(*selected, "scriptId") != scriptId_) selected = nullptr;
  double x, y;
  if (worldPos) {
    x = worldPos->x;
    y = worldPos->y;
  } else if (selected) {
    x = Num((*selected)["position"], "x") + (storedType == "memo" ? 40 : 300);
    y = Num((*selected)["position"], "y") + (storedType == "memo" ? -150 : 0);
  } else {
    x = 180 + static_cast<double>(items_.size()) * 36;
    y = 180;
  }
  Json node = Json::Object();
  node.set("id", Json::String(id));
  node.set("type", Json::String(storedType));
  Json pos = Json::Object();
  pos.set("x", Json::Number(x));
  pos.set("y", Json::Number(y));
  node.set("position", pos);
  node.set("data", CreateDefaultNodeData(type, doc_->json()));
  node.set("scriptId", Json::String(scriptId_));
  // Auto-link from the selected node when it has no outgoing line and is a plain one-output node.
  if (autoLink && storedType != "memo" && selected) {
    std::string st = Str(*selected, "type");
    std::string sid = Str(*selected, "id");
    bool hasOut = false;
    for (const Json& e : doc_->edges()->items())
      if (Str(e, "source") == sid) hasOut = true;
    if (st != "memo" && st != "choice" && st != "if" && st != "end" && st != "jump" && !hasOut) {
      Json e = Json::Object();
      e.set("id", Json::String("e_" + sid + "_" + id));
      e.set("source", Json::String(sid));
      e.set("sourceHandle", Json());
      e.set("target", Json::String(id));
      doc_->edges()->push(e);
    }
  }
  doc_->nodes()->push(node);
  sel_.clear();
  sel_.insert(id);
  primary_ = id;
  selEdge_.clear();
  changed(false);
  return id;
}

void GraphView::selectOnly(const std::string& id) {
  sel_.clear();
  selEdge_.clear();
  primary_ = id;
  if (!id.empty()) sel_.insert(id);
}

void GraphView::nodeDataChanged(const std::string& id) {
  layouts_.erase(id);
  codeDirty_ = true;
  collect();
  doc_->markDirty();
  if (onChanged) onChanged();
}
