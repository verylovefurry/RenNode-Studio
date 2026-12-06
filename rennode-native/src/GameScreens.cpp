#include "GameScreens.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "AnimatedImages.h"
#include "App.h"
#include "PluginScreenRenderer.h"
#include "ProjectDefaults.h"
#include "Utf.h"

namespace {
// Ren'Py preview palette (index.css --rp-*).
constexpr uint32_t kRpText = 0xFFFFFFFF;
constexpr uint32_t kRpSubtitle = 0xFFE2E8F0;
constexpr uint32_t kRpVersion = 0xFFCBD5E1;
constexpr uint32_t kRpAccent = 0xFF66C1E0;
constexpr uint32_t kRpThumb = 0xFF0099CC;
constexpr uint32_t kRpLabel = 0xFF99CCFF;
constexpr uint32_t kRpTrack = 0xFF555555;
constexpr uint32_t kRpPanel = 0xB3000000;
constexpr uint32_t kRpIdle = 0xFFCCCCCC;
constexpr uint32_t kRpMuted = 0xFF888888;
constexpr uint32_t kStage = 0xFF0A0E17;
// Tailwind line heights.
constexpr float kTight = 1.25f, kSnug = 1.375f, kBody = 1.5f;

bool Truthy(const Json& j) {
  switch (j.type()) {
    case Json::Type::Bool: return j.asBool();
    case Json::Type::Number: return j.asNumber() != 0;
    case Json::Type::String: return !j.asString().empty();
    case Json::Type::Null: return false;
    default: return true;
  }
}
double Num(const Json& j, double fallback) { return Truthy(j) && j.isNumber() ? j.asNumber() : fallback; }  // `x || fallback`
std::wstring Ws(const Json& j) { return Widen(j.str()); }
bool IsFalse(const Json& j) { return j.type() == Json::Type::Bool && !j.asBool(); }
GuiBox ItemBox(const Json& it) { return {it["x"].asNumber(), it["y"].asNumber(), it["w"].asNumber(), it["h"].asNumber()}; }
uint32_t Hex(int v) { return static_cast<uint32_t>(std::clamp(v, 0, 255)); }
}  // namespace

uint32_t CssColor(const std::string& in, uint32_t fallback) {
  std::string s;
  for (char c : in)
    if (c != ' ' && c != '\t') s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (s.empty()) return fallback;
  if (s[0] == '#') {
    std::string h = s.substr(1);
    for (char c : h)
      if (!std::isxdigit(static_cast<unsigned char>(c))) return fallback;
    auto nib = [](char c) { return static_cast<uint32_t>(std::isdigit(static_cast<unsigned char>(c)) ? c - '0' : c - 'a' + 10); };
    if (h.size() == 3 || h.size() == 4) {
      uint32_t r = nib(h[0]) * 17, gg = nib(h[1]) * 17, b = nib(h[2]) * 17, a = h.size() == 4 ? nib(h[3]) * 17 : 255;
      return (a << 24) | (r << 16) | (gg << 8) | b;
    }
    if (h.size() == 6 || h.size() == 8) {
      uint32_t v[4] = {0, 0, 0, 255};
      for (size_t i = 0; i < h.size() / 2; ++i) v[i] = nib(h[i * 2]) * 16 + nib(h[i * 2 + 1]);
      return (v[3] << 24) | (v[0] << 16) | (v[1] << 8) | v[2];
    }
    return fallback;
  }
  if (s.rfind("rgb", 0) == 0) {
    size_t open = s.find('(');
    if (open == std::string::npos) return fallback;
    double r = 0, gg = 0, b = 0, a = 1;
    int n = sscanf_s(s.c_str() + open + 1, "%lf,%lf,%lf,%lf", &r, &gg, &b, &a);
    if (n < 3) return fallback;
    return (Hex(static_cast<int>(std::lround(a * 255))) << 24) | (Hex(static_cast<int>(r)) << 16) | (Hex(static_cast<int>(gg)) << 8) | Hex(static_cast<int>(b));
  }
  if (s == "white") return 0xFFFFFFFF;
  if (s == "black") return 0xFF000000;
  if (s == "transparent") return 0;
  return fallback;
}

FontSpec FontFor(const Json& project, const AssetPathFn& asset, std::initializer_list<const Json*> refs) {
  FontSpec fallback;
  fallback.family = L"Malgun Gothic";
  for (const Json* r : refs) {
    if (!r || !Truthy(*r)) continue;
    std::string ref = r->str();
    if (ref.rfind("builtin:", 0) == 0) return fallback;
    for (const Json& f : project["fonts"].items())
      if (f["id"].str() == ref && !f["filePath"].str().empty()) {
        FontSpec spec;
        spec.file = asset(f["filePath"].str());
        spec.face = static_cast<int>(f["faceIndex"].asNumber());
        return spec;
      }
    return fallback;
  }
  return fallback;
}

ScreenFonts PreviewFonts(const Json& project, const AssetPathFn& asset, const Json* speaker) {
  const Json& f = project["settings"]["fonts"];
  const Json* sd = speaker ? &(*speaker)["dialogueFont"] : nullptr;
  const Json* sn = speaker ? &(*speaker)["nameFont"] : nullptr;
  return {FontFor(project, asset, {sd, &f["dialogue"], &f["global"]}), FontFor(project, asset, {sn, &f["name"], &f["global"]}),
          FontFor(project, asset, {&f["ui"], &f["global"]}), FontFor(project, asset, {&f["title"], &f["ui"], &f["global"]})};
}

const Json* SampleCharacter(const Json& project) {
  const Json& chars = project["characters"];
  for (const Json& c : chars.items())
    if (c["sprites"].size() > 0) return &c;
  return chars.size() ? &chars[0] : nullptr;
}

// ---------------------------------------------------------------------------------------------------

ScreenPainter::ScreenPainter(Gfx& g, const Json& project, AssetPathFn asset) : g_(g), project_(project), asset_(std::move(asset)) {
  W = static_cast<float>(Num(project["settings"]["resolutionWidth"], 1280));
  H = static_cast<float>(Num(project["settings"]["resolutionHeight"], 720));
}

ID2D1Bitmap* ScreenPainter::image(const std::string& rel, UINT maxDim) {
  if (rel.empty()) return nullptr;
  std::string resolved = ActiveAnimationFramePath(project_, rel, AnimNowSec());
  return g_.image(asset_(resolved), maxDim);
}

RichText ScreenPainter::rt(const FontSpec& f, float size, float lineHeight, bool bold) const {
  RichText t;
  t.font = f;
  t.size = size;
  t.lineHeight = lineHeight;
  t.bold = bold;
  return t;
}

void ScreenPainter::label(const std::wstring& s, float x, float y, const RichText& st, uint32_t color, bool shadow) {
  if (shadow) g_.richText(s, x, y + 2 * cssPx, st, 0xAB000000);  // 0 2px 0 rgba(0,0,0,0.67)
  g_.richText(s, x, y, st, color);
}

ScreenPainter::Place ScreenPainter::movable(const std::string& id, const std::wstring& lbl, const GuiBox& box, const RectF& frame, float ax, float ay, Resize resize,
                                            bool hidden, float contentW, float contentH, bool outlineHint) {
  float w = box.w && resize != Resize::None ? static_cast<float>(*box.w) * frame.w : contentW;
  float h = box.h && (resize == Resize::Both || resize == Resize::Aspect) ? static_cast<float>(*box.h) * frame.h : contentH;
  RectF r{frame.x + static_cast<float>(box.x) * frame.w - ax * w, frame.y + static_cast<float>(box.y) * frame.h - ay * h, w, h};
  if (hidden && !edit) return {r, false};
  if (edit) {
    ScreenItem it;
    it.id = id;
    it.label = lbl;
    it.rect = r;
    it.frame = frame;
    it.ax = ax;
    it.ay = ay;
    it.resize = resize;
    it.box = box;
    it.hidden = hidden;
    it.outlineHint = outlineHint;
    items.push_back(std::move(it));
  }
  return {r, true};
}

void ScreenPainter::beginHidden(bool hidden) {
  if (hidden) g_.pushOpacity(0.35f);
}
void ScreenPainter::endHidden(bool hidden) {
  if (hidden) g_.popOpacity();
}

void ScreenPainter::layers(const Json& list, const FontSpec& uiFont, const RectF& frame) {
  for (const Json& l : list.items()) {
    bool visible = l["visible"].asBool();
    if (!visible && !edit) continue;
    std::string kind = l["kind"].str("image");
    if (kind.empty()) kind = "image";
    std::string id = "layer:" + l["id"].str();
    std::wstring lbl = l["name"].str().empty() ? KindLabel(KindOf(kind)) : Ws(l["name"]);
    bool hidden = !visible;
    FontSpec font = Truthy(l["font"]) ? FontFor(project_, asset_, {&l["font"]}) : uiFont;
    GuiBox box = ItemBox(l);
    if (kind == "text") {
      std::wstring text = Truthy(l["text"]) ? Ws(l["text"]) : tx("텍스트");
      RichText st = rt(font, static_cast<float>(Num(l["textSize"], 24)), kTight);
      D2D1_SIZE_F sz = g_.richSize(text, st);
      Place p = movable(id, lbl, box, frame, 0, 0, Resize::None, hidden, sz.width, sz.height);
      if (!p.visible) continue;
      beginHidden(hidden);
      label(text, p.rect.x, p.rect.y, st, CssColor(l["color"].str(), kRpText));
      endHidden(hidden);
    } else if (kind == "button") {
      std::string img = l["filePath"].str();
      std::string hoverImg = l["hoverImage"].str();
      std::wstring text = Truthy(l["text"]) ? Ws(l["text"]) : Truthy(l["name"]) ? Ws(l["name"]) : tx("버튼");
      RichText st = rt(font, static_cast<float>(Num(l["textSize"], 22)), kSnug);
      D2D1_SIZE_F sz = img.empty() ? g_.richSize(text, st) : D2D1::SizeF(0, 0);
      Place p = movable(id, lbl, box, frame, 0, 0, img.empty() ? Resize::None : Resize::Aspect, hidden, sz.width, sz.height);
      if (!p.visible) continue;
      bool hv = !edit && p.rect.contains(mouseGameX, mouseGameY);
      if (!edit) customButtonHits.push_back({p.rect, l["action"].str(), l["actionArg"].str()});
      beginHidden(hidden);
      if (!img.empty()) {
        std::string useImg = (hv && !hoverImg.empty()) ? hoverImg : img;
        g_.drawImageFill(image(useImg), p.rect);
      } else {
        uint32_t col = hv ? CssColor(l["hoverColor"].str(), kRpAccent) : CssColor(l["color"].str(), kRpIdle);
        label(text, p.rect.x, p.rect.y, st, col);
      }
      endHidden(hidden);
    } else if (kind == "plugin") {
      Place p = movable(id, lbl, box, frame, 0, 0, Resize::Both, hidden, 0, 0);
      if (!p.visible) continue;
      beginHidden(hidden);
      std::string scName = l["pluginScreen"].str();
      PluginScreenRenderResult pr = RenderPluginScreenPreview(
          g_, project_, asset_, scName, {}, false, p.rect, uiFont,
          edit ? -10000.0f : mouseGameX, edit ? -10000.0f : mouseGameY);
      if (pr.rendered) {
        if (edit) {
          g_.strokeRect({p.rect.x + 0.5f * cssPx, p.rect.y + 0.5f * cssPx, p.rect.w - cssPx, p.rect.h - cssPx}, 0x55FFFFFF, cssPx, true);
        } else {
          for (const auto& b : pr.buttons) customButtonHits.push_back({b.rect, b.action, b.arg});
        }
      } else {
        g_.fillRect(p.rect, 0x1A7896FF);
        g_.strokeRect({p.rect.x + 0.5f * cssPx, p.rect.y + 0.5f * cssPx, p.rect.w - cssPx, p.rect.h - cssPx}, 0x73FFFFFF, cssPx, true);
        std::wstring text = Truthy(l["pluginScreen"]) ? tx("플러그인 화면 · {0}", {Ws(l["pluginScreen"])}) : tx("플러그인 화면을 고르세요");
        RichText st = rt(FontSpec{}, 16, kBody);
        st.wrapWidth = std::max(1.0f, p.rect.w - 16 * cssPx);
        st.align = TextAlign::Center;
        D2D1_SIZE_F sz = g_.richSize(text, st);
        g_.pushClip(p.rect);
        g_.richText(text, p.rect.x + 8 * cssPx, p.rect.y + (p.rect.h - sz.height) / 2, st, 0xB3FFFFFF);
        g_.popClip();
      }
      endHidden(hidden);
    } else {
      std::string img = l["filePath"].str();
      if (img.empty()) continue;
      Place p = movable(id, lbl, box, frame, 0, 0, Resize::Aspect, hidden, 0, 0);
      if (!p.visible) continue;
      beginHidden(hidden);
      g_.drawImageFill(image(img), p.rect);
      endHidden(hidden);
    }
  }
}

void ScreenPainter::button(const Json& b, const Json& style, const FontSpec& font, bool hiddenByScreen) {
  bool hidden = !b["visible"].asBool() || hiddenByScreen;
  if (hidden && !edit) return;
  std::string act = b["action"].str();
  std::string bid = b["id"].str();
  std::string hitKey = !act.empty() ? act : bid;
  bool hovered = !edit && !hoveredTitleAction.empty() && hitKey == hoveredTitleAction;
  std::string img = (hovered && !b["hoverImage"].str().empty()) ? b["hoverImage"].str() : b["idleImage"].str();
  std::wstring text = Ws(b["label"]);
  FontSpec f = Truthy(b["font"]) ? FontFor(project_, asset_, {&b["font"]}) : font;
  RichText st = rt(f, static_cast<float>(Num(style["size"], 22)), kSnug);
  D2D1_SIZE_F sz = img.empty() ? g_.richSize(text, st) : D2D1::SizeF(0, 0);
  Place p = movable("btn:" + bid, text, ItemBox(b), {0, 0, W, H}, 0, 0, img.empty() ? Resize::None : Resize::Aspect, hidden, sz.width, sz.height);
  if (!p.visible) return;
  if (!edit) titleHits.push_back({p.rect, hitKey});
  beginHidden(hidden);
  uint32_t col = hovered ? CssColor(style["hoverColor"].str(), kRpAccent) : CssColor(style["color"].str(), kRpIdle);
  if (!img.empty()) g_.drawImageFill(image(img), p.rect);
  else label(text, p.rect.x, p.rect.y, st, col);
  endHidden(hidden);
}

// ---------------------------------------------------------------------------------------------------

void ScreenPainter::sceneBackdrop(const Json* character) {
  const Json& bgs = project_["backgrounds"];
  if (bgs.size()) g_.drawImage(image(bgs[0]["filePath"].str()), {0, 0, W, H}, true);
  if (character && (*character)["sprites"].size()) {
    // bottom centred, 84% of the stage height
    ID2D1Bitmap* sp = image((*character)["sprites"][0]["filePath"].str());
    if (sp) {
      D2D1_SIZE_F s = sp->GetSize();
      float h = H * 0.84f, w = s.height > 0 ? s.width * h / s.height : 0;
      g_.drawImage(sp, {W / 2 - w / 2, H - h, w, h}, false);
    }
  }
}

void ScreenPainter::title(const Json& preset, const ScreenFonts& fonts) {
  const Json& ts = preset["title"];
  RectF screen{0, 0, W, H};
  if (Truthy(ts["backgroundPath"])) g_.drawImage(image(ts["backgroundPath"].str(), 2048), screen, true);
  if (ts["useOverlay"].asBool() && Truthy(ts["overlayPath"])) g_.drawImageFill(image(ts["overlayPath"].str(), 2048), screen);
  layers(ts["layers"], fonts.ui, screen);
  if (Truthy(ts["logoImagePath"])) {
    Place p = movable("logo", tx("로고"), BoxOf(ts["logoBox"]), screen, 0, 0, Resize::Aspect, false, 0, 0);
    g_.drawImage(image(ts["logoImagePath"].str()), p.rect, false);
  }
  bool showText = ts["showTitleText"].asBool();
  FontSpec titleFont = Truthy(ts["titleFont"]) ? FontFor(project_, asset_, {&ts["titleFont"]}) : fonts.title;
  {
    std::wstring text = Truthy(ts["titleText"]) ? Ws(ts["titleText"]) : Ws(project_["settings"]["gameTitle"]);
    RichText st = rt(titleFont, static_cast<float>(Num(ts["titleSize"], 52)), kTight, true);
    D2D1_SIZE_F sz = g_.richSize(text, st);
    Place p = movable("text", tx("게임 제목"), BoxOf(ts["titlePos"]), screen, 0, 0, Resize::None, !showText, sz.width, sz.height);
    if (p.visible) {
      beginHidden(!showText);
      label(text, p.rect.x, p.rect.y, st, CssColor(ts["titleColor"].str(), kRpText), true);
      endHidden(!showText);
    }
  }
  if (Truthy(ts["subtitleText"])) {
    FontSpec f = Truthy(ts["subtitleFont"]) ? FontFor(project_, asset_, {&ts["subtitleFont"]}) : titleFont;
    std::wstring text = Ws(ts["subtitleText"]);
    RichText st = rt(f, static_cast<float>(Num(ts["subtitleSize"], 22)), kTight);
    D2D1_SIZE_F sz = g_.richSize(text, st);
    Place p = movable("subtitle", tx("부제목"), BoxOf(ts["subtitlePos"]), screen, 0, 0, Resize::None, !showText, sz.width, sz.height);
    if (p.visible) {
      beginHidden(!showText);
      label(text, p.rect.x, p.rect.y, st, kRpSubtitle, true);
      endHidden(!showText);
    }
  }
  {
    bool hidden = !showText || !ts["showVersion"].asBool();
    std::wstring text = L"v" + Ws(project_["settings"]["version"]);
    RichText st = rt(FontSpec{}, 18, kTight);
    D2D1_SIZE_F sz = g_.richSize(text, st);
    Place p = movable("version", tx("버전"), BoxOf(ts["versionPos"]), screen, 0, 0, Resize::None, hidden, sz.width, sz.height);
    if (p.visible) {
      beginHidden(hidden);
      label(text, p.rect.x, p.rect.y, st, kRpVersion);
      endHidden(hidden);
    }
  }
  Json style = Json::Object();
  style.set("color", ts["menuTextColor"]);
  style.set("hoverColor", ts["menuHoverColor"]);
  style.set("size", ts["menuFontSize"]);
  for (const Json& b : ts["buttons"].items()) button(b, style, fonts.ui, false);
}

void ScreenPainter::say(const Json& preset, const ScreenFonts& fonts, const SayContent& c) {
  Json L = preset["layout"].isObject() ? preset["layout"] : CreateDefaultUiLayout();
  const Json& slots = preset["slots"];
  const Json& text = preset["text"];
  RectF screen{0, 0, W, H};
  if (c.showDialogue) {
    Place tb = movable("textbox", tx("대사창"), BoxOf(L["textbox"]), screen, 0, 0, Resize::Both, false, 0, 0);
    g_.drawImageFill(image(slots["textbox"].str(), 2048), tb.rect);
    layers(preset["layers"], fonts.ui, screen);
    if (!c.speaker.empty()) {
      float size = static_cast<float>(Num(text["nameSize"], 30));
      RichText st = rt(fonts.name, size, kTight, true);
      D2D1_SIZE_F sz = g_.richSize(c.speaker, st);
      float w = std::max(140.0f, sz.width + 36), h = sz.height + 10;  // padding 5px 18px, min-width 140px
      Place p = movable("namebox", tx("이름표"), BoxOf(L["namebox"]), screen, 0, 0, Resize::None, false, w, h);
      g_.drawImageFill(image(slots["namebox"].str()), p.rect);
      label(c.speaker, p.rect.x + (w - sz.width) / 2, p.rect.y + 5, st, c.speakerColor ? c.speakerColor : CssColor(text["nameColor"].str(), kRpText));
    }
    {
      GuiBox box = BoxOf(L["dialogue"]);
      float size = static_cast<float>(Num(text["dialogueSize"], 22));
      RichText st = rt(fonts.dialogue, size, 1.35f);
      st.wrapWidth = box.w ? std::max(1.0f, static_cast<float>(*box.w) * W) : 0;
      D2D1_SIZE_F sz = g_.richSize(c.dialogue, st);
      Place p = movable("dialogue", tx("대사 텍스트"), box, screen, 0, 0, Resize::Width, false, sz.width, std::max(30.0f, sz.height));
      uint32_t dlgCol = CssColor(text["dialogueColor"].str(), kRpText);
      if (c.dialogueSpans.empty()) label(c.dialogue, p.rect.x, p.rect.y, st, dlgCol);
      else g_.styledRichText(c.dialogue, c.dialogueSpans, p.rect.x, p.rect.y, st, dlgCol);
    }
    if (c.showAdvance) {
      float pulse = 0.55f + 0.45f * static_cast<float>(std::sin(AnimNowSec() * 6.0));
      uint32_t col = CssColor(text["dialogueColor"].str(), kRpText);
      uint32_t a = static_cast<uint32_t>(std::clamp(pulse, 0.2f, 1.0f) * 255.0f);
      col = (a << 24) | (col & 0x00FFFFFFu);
      float ix = tb.rect.x + tb.rect.w * 0.88f;
      float iy = tb.rect.y + tb.rect.h * 0.78f;
      std::vector<D2D1_POINT_2F> tri{D2D1::Point2F(ix, iy - 7), D2D1::Point2F(ix + 11, iy), D2D1::Point2F(ix, iy + 7)};
      g_.polyline(tri, col, 2.5f, false, false);
    }
  }
  if (c.quickMenu)
    for (const Json& b : preset["quickButtons"].items()) button(b, preset["quickStyle"], fonts.ui, IsFalse(text["showQuickMenu"]));
  if (!c.choices.empty()) {
    GuiBox box = BoxOf(L["choices"]);
    float size = static_cast<float>(Num(text["choiceSize"], 22));
    float w = box.w ? static_cast<float>(*box.w) * W : 0;
    RichText st = rt(fonts.ui, size, kBody);
    st.align = TextAlign::Center;
    st.wrapWidth = std::max(1.0f, w - 48);
    std::vector<float> heights;
    float total = 0;
    for (const std::wstring& ch : c.choices) {
      float hh = g_.richSize(ch, st).height + 16;  // padding 8px 24px
      heights.push_back(hh);
      total += hh;
    }
    total += 16 * static_cast<float>(c.choices.size() - 1);
    Place p = movable("choices", tx("선택지"), box, screen, 0.5f, 0.5f, Resize::Width, false, w, total);
    float y = p.rect.y;
    for (size_t i = 0; i < c.choices.size(); ++i) {
      RectF r{p.rect.x, y, p.rect.w, heights[i]};
      bool hov = !edit && static_cast<int>(i) == c.hoveredChoice;
      std::string slotImg = (hov && !slots["choiceHover"].str().empty()) ? slots["choiceHover"].str() : slots["choiceIdle"].str();
      g_.drawImageFill(image(slotImg), r);
      if (hov && slots["choiceHover"].str().empty()) g_.fillRect(r, 0x3366C1E0);
      uint32_t chCol = hov ? CssColor(text["choiceHoverColor"].str(), kRpAccent) : CssColor(text["choiceColor"].str(), kRpText);
      g_.richText(c.choices[i], r.x + 24, r.y + 8, st, chCol);
      if (!edit) choiceHits.push_back({r, static_cast<int>(i)});
      y += heights[i] + 16;
    }
  }
}

void ScreenPainter::slotParts(const Json& gm, const RectF& slot, bool editable) {
  Json fs = gm["slots"].isObject() ? gm["slots"] : CreateDefaultFileSlots();
  RichText st = rt(FontSpec{}, static_cast<float>(Num(fs["textSize"], 14)), kTight);
  uint32_t color = CssColor(fs["textColor"].str(), kRpText);
  GuiBox thumb = BoxOf(fs["thumb"]), time = BoxOf(fs["timeBox"]), name = BoxOf(fs["nameBox"]);
  if (!editable || !edit) {
    g_.fillRect({slot.x + static_cast<float>(thumb.x) * slot.w, slot.y + static_cast<float>(thumb.y) * slot.h, static_cast<float>(thumb.w.value_or(0.9)) * slot.w,
                 static_cast<float>(thumb.h.value_or(0.6)) * slot.h},
                0x47000000);
    g_.richText(tx("빈 슬롯"), slot.x + static_cast<float>(time.x) * slot.w, slot.y + static_cast<float>(time.y) * slot.h, st, color);
    return;
  }
  Place t = movable("slot:thumb", tx("슬롯 · 썸네일"), thumb, slot, 0, 0, Resize::Both, false, 0, 0);
  g_.fillRect(t.rect, 0x52000000);
  g_.strokeRect({t.rect.x + 0.5f * cssPx, t.rect.y + 0.5f * cssPx, t.rect.w - cssPx, t.rect.h - cssPx}, 0x2EFFFFFF, cssPx);
  std::wstring timeText = L"2026-11-26 21:30";
  D2D1_SIZE_F ts = g_.richSize(timeText, st);
  Place tp = movable("slot:time", tx("슬롯 · 저장 시각"), time, slot, 0, 0, Resize::None, false, ts.width, ts.height);
  g_.richText(timeText, tp.rect.x, tp.rect.y, st, color);
  bool hideName = !fs["showName"].asBool();
  std::wstring nameText = tx("저장 이름");
  D2D1_SIZE_F ns = g_.richSize(nameText, st);
  Place np = movable("slot:name", tx("슬롯 · 저장 이름"), name, slot, 0, 0, Resize::None, hideName, ns.width, ns.height);
  if (np.visible) {
    beginHidden(hideName);
    g_.richText(nameText, np.rect.x, np.rect.y, st, color);
    endHidden(hideName);
  }
}

void ScreenPainter::gameMenuContent(const Json& gm, const std::string& screen, const ScreenFonts& fonts, const RectF& a) {
  if (screen == "save" || screen == "load") {
    Json fs = gm["slots"].isObject() ? gm["slots"] : CreateDefaultFileSlots();
    std::string layout = fs["layout"].str();
    bool list = layout == "list";
    int cols = layout == "grid4x3" ? 4 : 3, rows = layout == "grid4x3" ? 3 : 2;
    float slotW = std::round(static_cast<float>(fs["slotW"].asNumber()) * W), slotH = std::round(static_cast<float>(fs["slotH"].asNumber()) * H);
    float spacing = static_cast<float>(fs["spacing"].asNumber());
    float contentH = static_cast<float>(gm["content"]["h"].isNumber() ? gm["content"]["h"].asNumber() : 0.7);
    float listH = std::max(100.0f, std::round(contentH * H) - 130);
    int count = list ? std::min(static_cast<int>(fs["listCount"].asNumber()), static_cast<int>(std::ceil(listH / std::max(1.0f, slotH + spacing))) + 1) : cols * rows;
    RichText head = rt(fonts.ui, 22, kBody);
    head.align = TextAlign::Center;
    std::wstring page = tx("페이지 1");
    D2D1_SIZE_F ps = g_.richSize(page, head);
    g_.richText(page, a.x + (a.w - ps.width) / 2, a.y, head, kRpAccent);
    auto drawSlot = [&](int i, const RectF& r) {
      std::string idle = fs["idleImage"].str();
      if (!idle.empty()) g_.drawImageFill(image(idle), r);
      else g_.fillRect(r, 0x8C00506E);
      slotParts(gm, r, i == 0);
    };
    float top = a.y + 60;
    if (list) {
      float blockW = slotW + 8 + 12;
      float x = a.x + (a.w - blockW) / 2;
      g_.pushClip({x, top, slotW, listH});
      for (int i = 0; i < count; ++i) drawSlot(i, {x, top + i * (slotH + spacing), slotW, slotH});
      g_.popClip();
      RectF bar{x + slotW + 8, top, 12, listH};
      g_.fillRect(bar, 0xB300506E);
      g_.fillRect({bar.x, bar.y, bar.w, bar.h * 0.22f}, kRpThumb);
    } else {
      float gridW = cols * slotW + (cols - 1) * spacing;
      float x = a.x + (a.w - gridW) / 2;
      for (int i = 0; i < count; ++i) drawSlot(i, {x + (i % cols) * (slotW + spacing), top + (i / cols) * (slotH + spacing), slotW, slotH});
    }
    const wchar_t* pager[] = {L"<", L"A", L"Q", L"1", L"2", L"3", L"4", L"5", L"6", L">"};
    RichText pt = rt(fonts.ui, 22, kBody);
    float total = 0;
    std::vector<float> ws;
    for (const wchar_t* p : pager) {
      ws.push_back(g_.richSize(p, pt).width);
      total += ws.back();
    }
    total += 14 * 9;
    float x = a.x + (a.w - total) / 2, y = a.bottom() - 22 * kBody;
    for (size_t i = 0; i < 10; ++i) {
      g_.richText(pager[i], x, y, pt, kRpMuted);
      x += ws[i] + 14;
    }
    return;
  }
  if (screen == "history") {
    const char* lines[] = {"안녕하세요. 처음 뵙겠습니다.", "오늘은 날씨가 정말 좋네요.", "다음에 또 만나요."};
    RichText nameSt = rt(fonts.dialogue, 22, kBody, true);
    nameSt.wrapWidth = 150;
    nameSt.align = TextAlign::Trailing;
    RichText lineSt = rt(fonts.dialogue, 22, kBody);
    lineSt.wrapWidth = std::max(1.0f, a.w - 20 - 150 - 20);
    float y = a.y + 10;
    for (const char* line : lines) {
      std::wstring t = tx(line);
      g_.richText(tx("에일린"), a.x + 10, y, nameSt, kRpLabel);
      g_.richText(t, a.x + 10 + 150 + 20, y, lineSt, kRpText);
      y += std::max(g_.richSize(t, lineSt).height, 33.0f) + 18;
    }
    return;
  }
  // preferences
  float x0 = a.x + 10, y0 = a.y + 10;
  RichText titleSt = rt(fonts.ui, 24, kBody), itemSt = rt(fonts.ui, 22, kBody);
  auto group = [&](float x, float y, const char* title, std::initializer_list<const char*> its) {
    std::wstring t = tx(title);
    float w = g_.richSize(t, titleSt).width;
    g_.richText(t, x, y, titleSt, kRpLabel);
    y += 36 + 6;
    bool first = true;
    for (const char* it : its) {
      std::wstring s = tx(it);
      w = std::max(w, g_.richSize(s, itemSt).width);
      g_.richText(s, x, y, itemSt, first ? kRpText : kRpMuted);
      y += 33 + 6;
      first = false;
    }
    return std::make_pair(w, y - 6);
  };
  auto g1 = group(x0, y0, "화면 모드", {"창 화면", "전체 화면"});
  auto g2 = group(x0 + g1.first + 60, y0, "넘기기", {"읽지 않은 지문", "선택지 이후", "화면 전환"});
  float y = std::max(g1.second, g2.second) + 40;
  float colW = (a.w - 20 - 30) / 2;
  const char* sliders[] = {"텍스트 속도", "배경음 음량", "자동 진행 시간", "효과음 음량"};
  for (int i = 0; i < 4; ++i) {
    float sx = x0 + (i % 2) * (colW + 30), sy = y + (i / 2) * (36 + 6 + 10 + 30);
    g_.richText(tx(sliders[i]), sx, sy, titleSt, kRpLabel);
    RectF track{sx, sy + 36 + 6, 350, 10};
    g_.fillRound(track, 5, kRpTrack);
    g_.fillRound({track.x, track.y, track.w * 0.6f, track.h}, 5, kRpAccent);
  }
}

void ScreenPainter::gameMenu(const Json& preset, const ScreenFonts& fonts, const std::string& screen, const std::function<void()>& backdrop) {
  const Json& gm = preset["gameMenus"][screen];
  RectF screenR{0, 0, W, H};
  FontSpec titleFont = Truthy(gm["titleFont"]) ? FontFor(project_, asset_, {&gm["titleFont"]}) : fonts.ui;
  bool overlay = screen == "history" && gm["historyMode"].str() == "overlay";
  auto drawTitle = [&] {
    bool hidden = !gm["showTitle"].asBool();
    std::wstring text = Ws(gm["titleText"]);
    RichText st = rt(titleFont, static_cast<float>(Num(gm["titleSize"], 32)), kTight);
    D2D1_SIZE_F sz = g_.richSize(text, st);
    Place p = movable("title", tx("화면 제목"), BoxOf(gm["titlePos"]), screenR, 0, 0, Resize::None, hidden, sz.width, sz.height);
    if (!p.visible) return;
    beginHidden(hidden);
    label(text, p.rect.x, p.rect.y, st, CssColor(gm["titleColor"].str(), kRpText));
    endHidden(hidden);
  };
  auto drawContent = [&] {
    Place p = movable("content", overlay ? tx("기록 내용") : tx("내용 영역"), BoxOf(gm["content"]), screenR, 0, 0, Resize::Both, false, 0, 0, true);
    g_.pushClip(p.rect);
    gameMenuContent(gm, screen, fonts, p.rect);
    g_.popClip();
  };
  if (overlay) {
    if (backdrop) {
      bool saved = edit;
      std::vector<ScreenItem> keep = std::move(items);
      edit = false;
      backdrop();
      edit = saved;
      items = std::move(keep);
    }
    GuiBox panel = gm["panel"].isObject() ? BoxOf(gm["panel"]) : GuiBox{0.12, 0.08, 0.76, 0.8};
    Place p = movable("panel", tx("기록 창"), panel, screenR, 0, 0, Resize::Both, false, 0, 0);
    if (Truthy(gm["panelImage"])) g_.drawImageFill(image(gm["panelImage"].str(), 2048), p.rect);
    else g_.fillRect(p.rect, CssColor(gm["panelColor"].str(), kRpPanel));
    layers(gm["layers"], fonts.ui, screenR);
    drawContent();
    drawTitle();
    for (const Json& b : gm["buttons"].items())
      if (b["id"].str() == "nav_return") button(b, gm["buttonStyle"], fonts.ui, false);
    return;
  }
  if (Truthy(gm["background"])) g_.drawImage(image(gm["background"].str(), 2048), screenR, true);
  if (gm["useOverlay"].asBool() && Truthy(gm["overlay"])) g_.drawImageFill(image(gm["overlay"].str(), 2048), screenR);
  layers(gm["layers"], fonts.ui, screenR);
  drawContent();
  for (const Json& b : gm["buttons"].items()) button(b, gm["buttonStyle"], fonts.ui, false);
  drawTitle();
}

void ScreenPainter::plugin(const Json& preset, const std::string& screen) {
  RectF screenR{0, 0, W, H};
  g_.fillRect(screenR, kStage);
  const Json& f = project_["settings"]["fonts"];
  FontSpec uiFont = FontFor(project_, asset_, {&f["ui"], &f["global"]});
  PluginScreenRenderResult pr = RenderPluginScreenPreview(g_, project_, asset_, screen, {}, false, screenR, uiFont, -10000.0f, -10000.0f);
  if (!pr.rendered) {
    std::wstring text = tx("플러그인 화면 “") + Widen(screen) + tx("”의 내용은 게임 실행 중에 표시됩니다. 여기서는 그 위에 얹을 이미지를 배치합니다.");
    RichText st = rt(FontSpec{}, 0.016f * W, kBody);
    st.wrapWidth = std::max(1.0f, W - 64 * cssPx);
    st.align = TextAlign::Center;
    D2D1_SIZE_F sz = g_.richSize(text, st);
    g_.richText(text, 32 * cssPx, (H - sz.height) / 2, st, 0x59FFFFFF);
  }
  layers(preset["pluginLayers"][screen], uiFont, screenR);
}
