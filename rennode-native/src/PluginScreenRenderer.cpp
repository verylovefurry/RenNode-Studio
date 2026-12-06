#include "PluginScreenRenderer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <memory>

#include "Utf.h"

namespace {

std::string TrimS(std::string_view s) {
  size_t a = 0;
  while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
  size_t b = s.size();
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
  return std::string(s.substr(a, b - a));
}

std::string LowerAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool IsWordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// Strip trailing `# comment` outside quotes.
std::string StripComment(std::string_view s) {
  char q = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    char c = s[i];
    if (q) {
      if (c == '\\' && i + 1 < s.size()) ++i;
      else if (c == q) q = 0;
    } else {
      if (c == '"' || c == '\'') q = c;
      else if (c == '#') return std::string(s.substr(0, i));
    }
  }
  return std::string(s);
}

std::string Unquote(std::string_view s) {
  std::string t = TrimS(s);
  if (t.size() >= 2 && ((t.front() == '"' && t.back() == '"') || (t.front() == '\'' && t.back() == '\''))) {
    std::string out;
    for (size_t i = 1; i + 1 < t.size(); ++i) {
      if (t[i] == '\\' && i + 2 < t.size()) {
        char n = t[++i];
        if (n == 'n') out.push_back('\n');
        else if (n == 't') out.push_back('\t');
        else out.push_back(n);
      } else {
        out.push_back(t[i]);
      }
    }
    return out;
  }
  return t;
}

bool ParseNum(std::string_view s, double& out) {
  std::string t = TrimS(s);
  if (t.empty()) return false;
  char* end = nullptr;
  double v = std::strtod(t.c_str(), &end);
  if (!end || end == t.c_str() || !std::isfinite(v)) return false;
  out = v;
  return true;
}

bool ParsePair(std::string_view s, double& a, double& b) {
  std::string t = TrimS(s);
  if (t.size() >= 2 && t.front() == '(' && t.back() == ')') t = t.substr(1, t.size() - 2);
  size_t comma = t.find(',');
  if (comma == std::string::npos) return false;
  return ParseNum(t.substr(0, comma), a) && ParseNum(t.substr(comma + 1), b);
}

// Parse Python-like argument list `a="x", b=True, c=10` into key->unquoted value (positional keys "_0", "_1"...).
std::map<std::string, std::string> ParseCallArgs(std::string_view inside) {
  std::map<std::string, std::string> out;
  size_t i = 0, n = inside.size();
  int posIdx = 0;
  while (i < n) {
    while (i < n && (inside[i] == ' ' || inside[i] == '\t' || inside[i] == ',')) ++i;
    if (i >= n) break;
    size_t start = i;
    int depth = 0;
    char q = 0;
    size_t eqPos = std::string::npos;
    while (i < n) {
      char c = inside[i];
      if (q) {
        if (c == '\\' && i + 1 < n) ++i;
        else if (c == q) q = 0;
      } else {
        if (c == '"' || c == '\'') q = c;
        else if (c == '(' || c == '[' || c == '{') ++depth;
        else if (c == ')' || c == ']' || c == '}') --depth;
        else if (c == '=' && depth == 0 && eqPos == std::string::npos) eqPos = i;
        else if (c == ',' && depth == 0) break;
      }
      ++i;
    }
    std::string part = TrimS(inside.substr(start, i - start));
    if (part.empty()) continue;
    if (eqPos != std::string::npos) {
      std::string k = TrimS(inside.substr(start, eqPos - start));
      std::string v = Unquote(inside.substr(eqPos + 1, i - (eqPos + 1)));
      if (!k.empty()) out[k] = v;
    } else {
      out["_" + std::to_string(posIdx++)] = Unquote(part);
    }
  }
  return out;
}

// Extracts color string from `"#151922F2"`, `Solid("#00000088")`, or `Frame(...)`.
uint32_t ExtractBgColor(const std::string& expr, bool& hasColor) {
  hasColor = false;
  std::string t = TrimS(expr);
  if (t.empty() || t == "None") return 0;
  if (t.rfind("Solid(", 0) == 0 && t.back() == ')') {
    t = t.substr(6, t.size() - 7);
  }
  std::string u = Unquote(t);
  if (u.empty()) return 0;
  if (u[0] == '#' || u.rfind("rgb", 0) == 0 || u == "white" || u == "black" || u == "transparent") {
    hasColor = true;
    return CssColor(u, 0xFF151922);
  }
  return 0;
}

std::string ResolveTextExpr(const std::string& expr, const std::map<std::string, std::string>& env) {
  std::string t = TrimS(expr);
  if (t.empty()) return "";
  // Quoted literal?
  if (t.size() >= 2 && ((t.front() == '"' && t.back() == '"') || (t.front() == '\'' && t.back() == '\''))) {
    std::string s = Unquote(t);
    // Simple [var] interpolation
    std::string out;
    for (size_t i = 0; i < s.size();) {
      if (s[i] == '[') {
        size_t close = s.find(']', i + 1);
        if (close != std::string::npos) {
          std::string key = TrimS(s.substr(i + 1, close - i - 1));
          auto it = env.find(key);
          if (it != env.end()) {
            out += it->second;
            i = close + 1;
            continue;
          }
        }
      }
      out.push_back(s[i++]);
    }
    return out;
  }
  // Direct variable / parameter identifier (e.g. `text message:`)
  auto it = env.find(t);
  if (it != env.end()) return it->second;
  return t;
}

// Parses simple Ren'Py button action expressions into (action, arg).
void ParseActionExpr(const std::string& expr, bool calledMode, std::string& outAction, std::string& outArg) {
  outAction.clear();
  outArg.clear();
  std::string t = TrimS(expr);
  if (t.size() >= 2 && t.front() == '(' && t.back() == ')') t = TrimS(t.substr(1, t.size() - 2));

  // Handle Python conditional expression: `A if called else B`
  size_t ifPos = t.find(" if ");
  size_t elsePos = t.find(" else ");
  if (ifPos != std::string::npos && elsePos != std::string::npos && elsePos > ifPos) {
    std::string cond = TrimS(t.substr(ifPos + 4, elsePos - (ifPos + 4)));
    bool condTrue = calledMode;
    if (cond.rfind("not ", 0) == 0) condTrue = !calledMode;
    t = condTrue ? TrimS(t.substr(0, ifPos)) : TrimS(t.substr(elsePos + 6));
  }

  auto extractFirstArg = [&](size_t lparen) -> std::string {
    size_t rp = t.find(')', lparen);
    if (rp == std::string::npos) return "";
    return Unquote(t.substr(lparen + 1, rp - lparen - 1));
  };

  if (t.find("Return(") != std::string::npos) {
    outAction = "return";
  } else if (size_t pHide = t.find("Hide("); pHide != std::string::npos) {
    outAction = "hide";
    outArg = extractFirstArg(pHide + 4);
  } else if (size_t pShow = t.find("Show("); pShow != std::string::npos) {
    outAction = "show";
    outArg = extractFirstArg(pShow + 4);
  } else if (size_t pNotify = t.find("Notify("); pNotify != std::string::npos) {
    outAction = "notify";
    outArg = extractFirstArg(pNotify + 6);
  } else if (size_t pJump = t.find("Jump("); pJump != std::string::npos) {
    outAction = "jump";
    outArg = extractFirstArg(pJump + 4);
  }
}

struct Widget {
  enum Kind { Root, Add, Frame, Fixed, VBox, HBox, Text, TextButton } kind = Root;
  int indent = -1;

  std::string text;       // resolved text for Text / TextButton, or image/Solid expr for Add
  std::string actionExpr; // for TextButton

  bool hasAlignX = false, hasAlignY = false;
  float alignX = 0.0f, alignY = 0.0f;
  bool hasPos = false;
  float posX = 0.0f, posY = 0.0f;
  bool hasXSize = false, hasYSize = false;
  float xsize = 0.0f, ysize = 0.0f;
  float padX = 0.0f, padY = 0.0f;
  bool hasPad = false;
  float spacing = 0.0f;

  bool hasBg = false;
  uint32_t bgColor = 0;
  bool hasHoverBg = false;
  uint32_t hoverBgColor = 0;

  float fontSize = 22.0f;
  uint32_t textColor = 0xFFFFFFFF;
  uint32_t hoverTextColor = 0;
  bool hasHoverTextColor = false;

  std::vector<std::unique_ptr<Widget>> children;
  float measW = 0.0f, measH = 0.0f;
};

void ApplyProp(Widget& w, const std::string& prop, const std::string& val) {
  double a = 0, b = 0;
  if (prop == "align") {
    if (ParsePair(val, a, b)) {
      w.hasAlignX = w.hasAlignY = true;
      w.alignX = static_cast<float>(a);
      w.alignY = static_cast<float>(b);
    }
  } else if (prop == "xalign") {
    if (ParseNum(val, a)) {
      w.hasAlignX = true;
      w.alignX = static_cast<float>(a);
    }
  } else if (prop == "yalign") {
    if (ParseNum(val, a)) {
      w.hasAlignY = true;
      w.alignY = static_cast<float>(a);
    }
  } else if (prop == "pos") {
    if (ParsePair(val, a, b)) {
      w.hasPos = true;
      w.posX = static_cast<float>(a);
      w.posY = static_cast<float>(b);
    }
  } else if (prop == "xsize") {
    if (ParseNum(val, a)) {
      w.hasXSize = true;
      w.xsize = static_cast<float>(a);
    }
  } else if (prop == "ysize") {
    if (ParseNum(val, a)) {
      w.hasYSize = true;
      w.ysize = static_cast<float>(a);
    }
  } else if (prop == "xysize") {
    if (ParsePair(val, a, b)) {
      w.hasXSize = w.hasYSize = true;
      w.xsize = static_cast<float>(a);
      w.ysize = static_cast<float>(b);
    }
  } else if (prop == "padding" || prop == "xpadding" || prop == "ypadding") {
    if (prop == "padding") {
      if (ParsePair(val, a, b)) {
        w.padX = static_cast<float>(a);
        w.padY = static_cast<float>(b);
        w.hasPad = true;
      } else if (ParseNum(val, a)) {
        w.padX = w.padY = static_cast<float>(a);
        w.hasPad = true;
      }
    } else if (prop == "xpadding" && ParseNum(val, a)) {
      w.padX = static_cast<float>(a);
      w.hasPad = true;
    } else if (prop == "ypadding" && ParseNum(val, a)) {
      w.padY = static_cast<float>(a);
      w.hasPad = true;
    }
  } else if (prop == "spacing") {
    if (ParseNum(val, a)) w.spacing = static_cast<float>(a);
  } else if (prop == "background") {
    bool ok = false;
    uint32_t c = ExtractBgColor(val, ok);
    if (ok) {
      w.hasBg = true;
      w.bgColor = c;
    }
  } else if (prop == "hover_background") {
    bool ok = false;
    uint32_t c = ExtractBgColor(val, ok);
    if (ok) {
      w.hasHoverBg = true;
      w.hoverBgColor = c;
    }
  } else if (prop == "size" || prop == "text_size") {
    if (ParseNum(val, a)) w.fontSize = static_cast<float>(std::clamp(a, 8.0, 120.0));
  } else if (prop == "color" || prop == "text_color") {
    bool ok = false;
    uint32_t c = ExtractBgColor(val, ok);
    if (ok) w.textColor = c;
  } else if (prop == "hover_color" || prop == "text_hover_color") {
    bool ok = false;
    uint32_t c = ExtractBgColor(val, ok);
    if (ok) {
      w.hasHoverTextColor = true;
      w.hoverTextColor = c;
    }
  } else if (prop == "action") {
    w.actionExpr = val;
  }
}

// Parse inline properties after `text "hi" size 18 color "#fff"`
void ApplyInlineProps(Widget& w, std::string_view tail) {
  std::string s = TrimS(tail);
  if (!s.empty() && s.back() == ':') s.pop_back();
  size_t i = 0, n = s.size();
  auto nextTok = [&]() -> std::string {
    while (i < n && (s[i] == ' ' || s[i] == '\t')) ++i;
    if (i >= n) return "";
    size_t st = i;
    if (s[i] == '"' || s[i] == '\'') {
      char q = s[i++];
      while (i < n && s[i] != q) {
        if (s[i] == '\\' && i + 1 < n) ++i;
        ++i;
      }
      if (i < n) ++i;
      return s.substr(st, i - st);
    }
    if (s[i] == '(') {
      int d = 0;
      while (i < n) {
        if (s[i] == '(') ++d;
        else if (s[i] == ')' && --d == 0) {
          ++i;
          break;
        }
        ++i;
      }
      return s.substr(st, i - st);
    }
    while (i < n && s[i] != ' ' && s[i] != '\t') ++i;
    return s.substr(st, i - st);
  };
  while (i < n) {
    std::string k = nextTok();
    if (k.empty()) break;
    std::string v = nextTok();
    if (v.empty()) break;
    ApplyProp(w, k, v);
  }
}

struct FoundScreen {
  std::string code;
  std::map<std::string, std::string> defaults;
  std::vector<std::string> bodyLines;
};

bool FindScreenBlock(const Json& project, const std::string& screenName, FoundScreen& out) {
  for (const Json& pl : project["plugins"].items()) {
    if (!pl["enabled"].asBool()) continue;
    std::string code = pl["code"].str();
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos <= code.size()) {
      size_t nl = code.find('\n', pos);
      std::string ln = (nl == std::string::npos) ? code.substr(pos) : code.substr(pos, nl - pos);
      if (!ln.empty() && ln.back() == '\r') ln.pop_back();
      lines.push_back(std::move(ln));
      if (nl == std::string::npos) break;
      pos = nl + 1;
    }

    for (size_t i = 0; i < lines.size(); ++i) {
      const std::string& l = lines[i];
      if (l.rfind("screen", 0) != 0) continue;
      size_t k = 6;
      while (k < l.size() && (l[k] == ' ' || l[k] == '\t')) ++k;
      if (k == 6 || k >= l.size()) continue;
      size_t ns = k;
      while (k < l.size() && IsWordChar(l[k])) ++k;
      if (l.substr(ns, k - ns) != screenName) continue;

      // Parse optional `(param=default, ...)`
      size_t lp = l.find('(', k);
      size_t rp = (lp != std::string::npos) ? l.rfind(')') : std::string::npos;
      if (lp != std::string::npos && rp != std::string::npos && rp > lp) {
        out.defaults = ParseCallArgs(std::string_view(l).substr(lp + 1, rp - lp - 1));
      }
      // Collect all indented lines belonging to this screen block
      for (size_t j = i + 1; j < lines.size(); ++j) {
        const std::string& bl = lines[j];
        if (TrimS(bl).empty()) continue;
        if (bl[0] != ' ' && bl[0] != '\t') break;
        out.bodyLines.push_back(bl);
      }
      return true;
    }
  }
  return false;
}

void MeasureWidget(Widget& w, Gfx& g, const FontSpec& uiFont, float maxW) {
  auto makeRt = [&](float sz) {
    RichText r;
    r.font = uiFont;
    r.size = sz;
    r.lineHeight = 1.35f;
    r.wrapWidth = std::max(40.0f, maxW);
    return r;
  };
  if (w.kind == Widget::Text) {
    RichText rt = makeRt(w.fontSize);
    D2D1_SIZE_F s = g.richSize(Widen(w.text), rt);
    w.measW = w.hasXSize ? w.xsize : s.width;
    w.measH = w.hasYSize ? w.ysize : s.height;
    return;
  }
  if (w.kind == Widget::TextButton) {
    RichText rt = makeRt(w.fontSize);
    rt.wrapWidth = 0;
    D2D1_SIZE_F s = g.richSize(Widen(w.text), rt);
    float px = w.hasPad ? w.padX : 14.0f;
    float py = w.hasPad ? w.padY : 8.0f;
    w.measW = w.hasXSize ? w.xsize : (s.width + px * 2.0f);
    w.measH = w.hasYSize ? w.ysize : (s.height + py * 2.0f);
    return;
  }
  if (w.kind == Widget::Add) {
    w.measW = w.hasXSize ? w.xsize : maxW;
    w.measH = w.hasYSize ? w.ysize : 0.0f;
    return;
  }
  float innerMax = w.hasXSize ? std::max(40.0f, w.xsize - w.padX * 2.0f) : std::max(40.0f, maxW - w.padX * 2.0f);
  for (auto& c : w.children) MeasureWidget(*c, g, uiFont, innerMax);

  if (w.kind == Widget::VBox) {
    float tw = 0.0f, th = 0.0f;
    for (size_t i = 0; i < w.children.size(); ++i) {
      tw = std::max(tw, w.children[i]->measW);
      th += w.children[i]->measH + (i ? w.spacing : 0.0f);
    }
    w.measW = w.hasXSize ? w.xsize : tw;
    w.measH = w.hasYSize ? w.ysize : th;
  } else if (w.kind == Widget::HBox) {
    float tw = 0.0f, th = 0.0f;
    for (size_t i = 0; i < w.children.size(); ++i) {
      tw += w.children[i]->measW + (i ? w.spacing : 0.0f);
      th = std::max(th, w.children[i]->measH);
    }
    w.measW = w.hasXSize ? w.xsize : tw;
    w.measH = w.hasYSize ? w.ysize : th;
  } else if (w.kind == Widget::Frame) {
    float px = w.hasPad ? w.padX : 12.0f;
    float py = w.hasPad ? w.padY : 10.0f;
    float cw = 0.0f, ch = 0.0f;
    for (auto& c : w.children) {
      cw = std::max(cw, c->measW);
      ch = std::max(ch, c->measH);
    }
    w.measW = w.hasXSize ? w.xsize : (cw + px * 2.0f);
    w.measH = w.hasYSize ? w.ysize : (ch + py * 2.0f);
  } else {
    float cw = 0.0f, ch = 0.0f;
    for (auto& c : w.children) {
      cw = std::max(cw, c->measW);
      ch = std::max(ch, c->measH);
    }
    w.measW = w.hasXSize ? w.xsize : cw;
    w.measH = w.hasYSize ? w.ysize : ch;
  }
}

void DrawWidget(const Widget& w, Gfx& g, const AssetPathFn& asset, const FontSpec& uiFont, const RectF& area,
                bool calledMode, float mx, float my, std::vector<PluginScreenButtonHit>& hits) {
  auto placeChild = [&](const Widget& c, const RectF& box) -> RectF {
    float cw = (c.kind == Widget::Add && !c.hasXSize) ? box.w : std::min(c.measW, box.w);
    float ch = (c.kind == Widget::Add && !c.hasYSize) ? box.h : c.measH;
    float cx = box.x;
    float cy = box.y;
    if (c.hasPos) {
      cx = box.x + (c.posX <= 1.0f && c.posX > 0.0f ? c.posX * box.w : c.posX);
      cy = box.y + (c.posY <= 1.0f && c.posY > 0.0f ? c.posY * box.h : c.posY);
    } else {
      if (c.hasAlignX) cx = box.x + (box.w - cw) * c.alignX;
      if (c.hasAlignY) cy = box.y + (box.h - ch) * c.alignY;
    }
    return {cx, cy, cw, ch};
  };

  if (w.kind == Widget::Root || w.kind == Widget::Fixed) {
    for (const auto& c : w.children) {
      RectF cr = placeChild(*c, area);
      DrawWidget(*c, g, asset, uiFont, cr, calledMode, mx, my, hits);
    }
    return;
  }
  if (w.kind == Widget::Add) {
    bool isCol = false;
    uint32_t col = ExtractBgColor(w.text, isCol);
    if (isCol) {
      g.fillRect(area, col);
    } else if (asset) {
      std::string rel = Unquote(w.text);
      if (!rel.empty()) {
        if (ID2D1Bitmap* bmp = g.image(asset(rel), 1600)) g.drawImageFill(bmp, area);
      }
    }
    return;
  }
  if (w.kind == Widget::Frame) {
    uint32_t bg = w.hasBg ? w.bgColor : 0xEB151922;
    g.fillRound(area, 10.0f, bg);
    g.strokeRound({area.x + 0.5f, area.y + 0.5f, area.w - 1.0f, area.h - 1.0f}, 10.0f, 0x44FFFFFF, 1.0f);
    float px = w.hasPad ? w.padX : 12.0f;
    float py = w.hasPad ? w.padY : 10.0f;
    RectF inner{area.x + px, area.y + py, std::max(1.0f, area.w - px * 2.0f), std::max(1.0f, area.h - py * 2.0f)};
    for (const auto& c : w.children) {
      RectF cr = placeChild(*c, inner);
      DrawWidget(*c, g, asset, uiFont, cr, calledMode, mx, my, hits);
    }
    return;
  }
  if (w.kind == Widget::VBox) {
    float cy = area.y;
    for (size_t i = 0; i < w.children.size(); ++i) {
      const Widget& c = *w.children[i];
      float cw = std::min(c.measW, area.w);
      float cx = c.hasAlignX ? (area.x + (area.w - cw) * c.alignX) : area.x;
      DrawWidget(c, g, asset, uiFont, {cx, cy, cw, c.measH}, calledMode, mx, my, hits);
      cy += c.measH + w.spacing;
    }
    return;
  }
  if (w.kind == Widget::HBox) {
    float cx = area.x;
    for (size_t i = 0; i < w.children.size(); ++i) {
      const Widget& c = *w.children[i];
      float cy = c.hasAlignY ? (area.y + (area.h - c.measH) * c.alignY) : area.y;
      DrawWidget(c, g, asset, uiFont, {cx, cy, c.measW, c.measH}, calledMode, mx, my, hits);
      cx += c.measW + w.spacing;
    }
    return;
  }
  if (w.kind == Widget::Text) {
    RichText rt;
    rt.font = uiFont;
    rt.size = w.fontSize;
    rt.lineHeight = 1.35f;
    rt.wrapWidth = std::max(1.0f, area.w);
    rt.align = (w.hasAlignX && w.alignX >= 0.4f && w.alignX <= 0.6f) ? TextAlign::Center : TextAlign::Leading;
    g.richText(Widen(w.text), area.x, area.y, rt, w.textColor);
    return;
  }
  if (w.kind == Widget::TextButton) {
    bool hv = area.contains(mx, my);
    if (w.hasBg || w.hasHoverBg) {
      uint32_t bg = (hv && w.hasHoverBg) ? w.hoverBgColor : (w.hasBg ? w.bgColor : 0x33FFFFFF);
      g.fillRound(area, 8.0f, bg);
    } else if (hv) {
      g.fillRound(area, 8.0f, 0x28FFFFFF);
    }
    RichText rt;
    rt.font = uiFont;
    rt.size = w.fontSize;
    rt.lineHeight = 1.25f;
    rt.bold = true;
    D2D1_SIZE_F ts = g.richSize(Widen(w.text), rt);
    uint32_t tc = (hv && w.hasHoverTextColor) ? w.hoverTextColor : w.textColor;
    g.richText(Widen(w.text), area.x + (area.w - ts.width) * 0.5f, area.y + (area.h - ts.height) * 0.5f, rt, tc);

    PluginScreenButtonHit hit;
    hit.rect = area;
    ParseActionExpr(w.actionExpr, calledMode, hit.action, hit.arg);
    hits.push_back(std::move(hit));
  }
}

}  // namespace

PluginScreenRenderResult RenderPluginScreenPreview(
    Gfx& g, const Json& project, const AssetPathFn& asset, const std::string& screenName,
    const std::map<std::string, std::string>& runtimeArgs, bool calledMode, const RectF& bounds,
    const FontSpec& uiFont, float mouseGameX, float mouseGameY) {
  PluginScreenRenderResult res;
  if (screenName.empty() || bounds.w <= 8.0f || bounds.h <= 8.0f) return res;

  FoundScreen fs;
  if (!FindScreenBlock(project, screenName, fs)) return res;

  std::map<std::string, std::string> env = fs.defaults;
  for (const auto& kv : runtimeArgs) env[kv.first] = kv.second;

  auto root = std::make_unique<Widget>();
  root->kind = Widget::Root;
  root->indent = -1;
  std::vector<Widget*> stack{root.get()};

  for (const std::string& raw : fs.bodyLines) {
    std::string noComment = StripComment(raw);
    if (TrimS(noComment).empty()) continue;
    int indent = 0;
    for (char c : noComment) {
      if (c == ' ') ++indent;
      else if (c == '\t') indent += 4;
      else break;
    }
    std::string line = TrimS(noComment);
    while (stack.size() > 1 && indent <= stack.back()->indent) stack.pop_back();
    Widget* parent = stack.back();

    // Parse keyword
    size_t sp = 0;
    while (sp < line.size() && line[sp] != ' ' && line[sp] != '\t' && line[sp] != ':') ++sp;
    std::string kw = line.substr(0, sp);
    std::string rest = TrimS(line.substr(sp));

    if (kw == "modal") {
      if (LowerAscii(rest) == "true") res.modal = true;
      continue;
    }
    if (kw == "zorder" || kw == "tag" || kw == "style_prefix" || kw == "use") continue;

    auto pushContainer = [&](Widget::Kind kind) {
      auto w = std::make_unique<Widget>();
      w->kind = kind;
      w->indent = indent;
      if (!rest.empty() && rest != ":") ApplyInlineProps(*w, rest);
      Widget* ptr = w.get();
      parent->children.push_back(std::move(w));
      stack.push_back(ptr);
    };

    if (kw == "frame" || kw == "window") {
      pushContainer(Widget::Frame);
    } else if (kw == "fixed") {
      pushContainer(Widget::Fixed);
    } else if (kw == "vbox") {
      pushContainer(Widget::VBox);
    } else if (kw == "hbox") {
      pushContainer(Widget::HBox);
    } else if (kw == "add") {
      auto w = std::make_unique<Widget>();
      w->kind = Widget::Add;
      w->indent = indent;
      bool hasBlock = !rest.empty() && rest.back() == ':';
      if (hasBlock) rest.pop_back();
      w->text = TrimS(rest);
      Widget* ptr = w.get();
      parent->children.push_back(std::move(w));
      if (hasBlock) stack.push_back(ptr);
    } else if (kw == "text" || kw == "textbutton") {
      auto w = std::make_unique<Widget>();
      w->kind = (kw == "text") ? Widget::Text : Widget::TextButton;
      w->indent = indent;
      bool hasBlock = !rest.empty() && rest.back() == ':';
      if (hasBlock) rest = TrimS(rest.substr(0, rest.size() - 1));
      // First argument is text expression (quoted string or identifier)
      std::string textExpr, inlineTail;
      if (!rest.empty() && (rest[0] == '"' || rest[0] == '\'')) {
        char q = rest[0];
        size_t i = 1;
        while (i < rest.size() && rest[i] != q) {
          if (rest[i] == '\\' && i + 1 < rest.size()) ++i;
          ++i;
        }
        if (i < rest.size()) ++i;
        textExpr = rest.substr(0, i);
        inlineTail = TrimS(rest.substr(i));
      } else {
        size_t s2 = rest.find_first_of(" \t");
        if (s2 == std::string::npos) textExpr = rest;
        else {
          textExpr = rest.substr(0, s2);
          inlineTail = TrimS(rest.substr(s2));
        }
      }
      w->text = ResolveTextExpr(textExpr, env);
      if (!inlineTail.empty()) ApplyInlineProps(*w, inlineTail);
      Widget* ptr = w.get();
      parent->children.push_back(std::move(w));
      if (hasBlock) stack.push_back(ptr);
    } else {
      // Property line belonging to `parent`
      if (parent != root.get()) ApplyProp(*parent, kw, rest);
    }
  }

  if (root->children.empty()) return res;

  MeasureWidget(*root, g, uiFont, bounds.w);
  g.pushClip(bounds);
  DrawWidget(*root, g, asset, uiFont, bounds, calledMode, mouseGameX, mouseGameY, res.buttons);
  g.popClip();
  res.rendered = true;
  return res;
}

bool ParseRenpyScreenCallLine(const std::string& line, bool& isCall, std::string& screenName,
                              std::map<std::string, std::string>& args) {
  isCall = false;
  screenName.clear();
  args.clear();
  std::string t = TrimS(StripComment(line));
  size_t pos = 0;
  if (t.rfind("call screen ", 0) == 0) {
    isCall = true;
    pos = 12;
  } else if (t.rfind("show screen ", 0) == 0) {
    isCall = false;
    pos = 12;
  } else {
    return false;
  }
  while (pos < t.size() && (t[pos] == ' ' || t[pos] == '\t')) ++pos;
  size_t ns = pos;
  while (pos < t.size() && IsWordChar(t[pos])) ++pos;
  if (pos == ns) return false;
  screenName = t.substr(ns, pos - ns);

  size_t lp = t.find('(', pos);
  size_t rp = (lp != std::string::npos) ? t.rfind(')') : std::string::npos;
  if (lp != std::string::npos && rp != std::string::npos && rp > lp) {
    args = ParseCallArgs(std::string_view(t).substr(lp + 1, rp - lp - 1));
  }
  return true;
}
