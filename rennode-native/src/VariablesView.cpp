#include "VariablesView.h"

#include <algorithm>
#include <cmath>

#include "App.h"
#include "Js.h"
#include "PluginManifest.h"
#include "SystemMessages.h"
#include "Theme.h"
#include "Utf.h"

namespace {
constexpr float kInputH = 34, kFieldH = 18 + 6 + 34;
std::wstring W(const std::string& s) { return Widen(s); }
std::string N(const std::wstring& s) { return Narrow(s); }
std::wstring Trim(const std::wstring& s) {
  size_t a = s.find_first_not_of(L" \t\r\n　");
  if (a == std::wstring::npos) return L"";
  size_t b = s.find_last_not_of(L" \t\r\n　");
  return s.substr(a, b - a + 1);
}
}  // namespace

Json& VariablesView::settings() {
  Json* s = project().find("settings");
  if (!s || !s->isObject()) {
    project().set("settings", Json::Object());
    s = project().find("settings");
  }
  return *s;
}

Json& VariablesView::array(const char* key) {
  Json* a = project().find(key);
  if (!a || !a->isArray()) {
    project().set(key, Json::Array());
    a = project().find(key);
  }
  return *a;
}

void VariablesView::touched() {
  h_.doc->markDirty();
  if (h_.changed) h_.changed();
  if (invalidate_) invalidate_();
}

RectF VariablesView::section(float innerH, Glyph glyph, uint32_t glyphColor, const std::wstring& title, const std::wstring& aside) {
  // p-5 rounded-xl card with an icon + title row (space-y-4 below it)
  RectF r = take(20 + 22 + 16 + innerH + 20);
  gfx_->fillRound(r, theme::radiusCard, theme::paper2);
  gfx_->strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusCard, theme::rule);
  DrawGlyph(*gfx_, glyph, r.x + 28, r.y + 31, 16, glyphColor);
  gfx_->text(title, {r.x + 44, r.y + 20, r.w - 64, 22}, {15.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  if (!aside.empty()) gfx_->text(aside, {r.x + 20, r.y + 20, r.w - 40, 22}, {12.5f}, theme::muted, TextAlign::Trailing);
  gap(24);  // space-y-6 between sections
  return {r.x + 20, r.y + 20 + 22 + 16, r.w - 40, innerH};
}

void VariablesView::paint(const RectF& bounds, float mouseX, float mouseY) {
  Gfx& g = *gfx_;
  bounds_ = bounds;
  beginForm(mouseX, mouseY);
  if (!defaultsSet_) {
    plugCode_ = tx("init python:\n    # 커스텀 렌파이 파이썬 플러그인 예시\n    def custom_helper():\n        return True\n");
    defaultsSet_ = true;
  }
  g.fillRect(bounds, theme::paper);
  clip_ = bounds;
  g.pushClip(bounds);
  contentH_ = std::max(contentH_, 1.0f);
  scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, contentH_ - bounds.h));
  float w = std::min(1024.0f, bounds.w - 48);  // max-w-5xl, centred
  col_ = {bounds.x + (bounds.w - w) / 2, 0, w, 0};
  y_ = bounds.y + 24 - scroll_;
  float startY = y_;
  Json& st = settings();

  // ---- Text output and typing sound
  {
    RectF in = section(kFieldH, Glyph::Keyboard, theme::accent, tx("텍스트 출력 및 타이핑 효과음 설정"));
    auto cells = split(in, 4, 16);
    // default typing sound
    label({cells[0].x, cells[0].y, cells[0].w, 18}, tx("기본 타이핑 효과음"));
    std::string cur = st["defaultTypingSfxId"].str();
    std::vector<PopupItem> items{{tx("사용 안 함"), L"", cur.empty()}};
    std::vector<std::string> ids{""};
    std::wstring shown = tx("사용 안 함");
    for (const Json& a : project()["audio"].items()) {
      if (a["category"].str() == "bgm") continue;
      bool sel = !cur.empty() && a["id"].str() == cur;
      if (sel) shown = W(a["name"].str());
      items.push_back({W(a["name"].str()), L"", sel});
      ids.push_back(a["id"].str());
    }
    select({cells[0].x, cells[0].y + 24, cells[0].w, kInputH}, items, shown, [this, ids](int i) {
      settings().set("defaultTypingSfxId", Json::String(ids[static_cast<size_t>(i)]));
      touched();
    });
    // typing volume
    double vol = st["typingSfxVolume"].isNumber() ? st["typingSfxVolume"].asNumber() : 0.35;
    label({cells[1].x, cells[1].y, cells[1].w, 18}, tx("타이핑음 볼륨 (") + std::to_wstring(static_cast<int>(Round(vol * 100))) + L"%)");
    slider("vars:typingVol", {cells[1].x, cells[1].y + 32, cells[1].w, 20}, vol, 0, 1, 0.05, [this](double v) {
      settings().set("typingSfxVolume", Json::Number(v));
      touched();
    });
    // characters per second
    label({cells[2].x, cells[2].y, cells[2].w, 18}, tx("기본 출력 속도 (초당 글자수)"));
    double cps = st["defaultTextCps"].isNumber() ? st["defaultTextCps"].asNumber() : 38;
    numberInput("vars:cps", {cells[2].x, cells[2].y + 24, cells[2].w, kInputH}, cps, [this](double v) {
      settings().set("defaultTextCps", Json::Number(v));
      touched();
    });
    // resolution
    label({cells[3].x, cells[3].y, cells[3].w, 18}, tx("게임 해상도"));
    double rw = st["resolutionWidth"].asNumber(), rh = st["resolutionHeight"].asNumber();
    const std::pair<int, int> res[] = {{1280, 720}, {1920, 1080}};
    const wchar_t* labels[] = {L"1280 × 720 (HD 16:9)", L"1920 × 1080 (FHD 16:9)"};
    std::vector<PopupItem> ritems;
    // A value outside the list shows as "W × H", like a <select> whose value has no option.
    std::wstring rshown = W(FormatJsNumber(rw)) + L" × " + W(FormatJsNumber(rh));
    for (int i = 0; i < 2; ++i) {
      bool sel = rw == res[i].first && rh == res[i].second;
      if (sel) rshown = labels[i];
      ritems.push_back({labels[i], L"", sel, true});
    }
    select({cells[3].x, cells[3].y + 24, cells[3].w, kInputH}, ritems, rshown, [this](int i) {
      Json& s = settings();
      s.set("resolutionWidth", Json::Number(i == 0 ? 1280 : 1920));
      s.set("resolutionHeight", Json::Number(i == 0 ? 720 : 1080));
      touched();
    }, true);
  }

  // ---- Variables
  {
    const Json& vars = project()["variables"];
    int rows = static_cast<int>((vars.size() + 1) / 2);
    float listH = rows ? rows * 38.0f + (rows - 1) * 8.0f : 0;
    RectF in = section(kFieldH + (rows ? 16 + listH : 0), Glyph::Database, theme::accent2, tx("이벤트 변수 관리 (일반 및 영구 persistent 변수)"));
    float x = in.x;
    label({x, in.y, 208, 18}, tx("변수 이름"));
    textInput("vars:name", {x, in.y + 24, 208, kInputH}, varName_, [this](const std::wstring& s) { varName_ = s; }, false, nullptr, tx("예: 루프 1회차"));
    x += 218;
    label({x, in.y, 128, 18}, tx("형식"));
    const std::pair<const char*, const char*> types[] = {{"boolean", "True/False"}, {"number", "숫자"}, {"string", "문자열"}};
    std::vector<PopupItem> titems;
    std::vector<std::string> tvals;
    std::wstring tshown;
    for (const auto& t : types) {
      std::wstring lbl = std::string(t.first) == "boolean" ? L"True/False" : tx(t.second);
      titems.push_back({lbl, L"", varType_ == t.first});
      tvals.push_back(t.first);
      if (varType_ == t.first) tshown = lbl;
    }
    select({x, in.y + 24, 128, kInputH}, titems, tshown, [this, tvals](int i) {
      varType_ = tvals[static_cast<size_t>(i)];
      varDefault_ = varType_ == "boolean" ? L"false" : varType_ == "number" ? L"0" : L"";
    });
    x += 138;
    label({x, in.y, 144, 18}, tx("초기값"));
    if (varType_ == "boolean") {
      bool on = varDefault_ == L"true";
      select({x, in.y + 24, 144, kInputH}, {{L"False", L"", !on}, {L"True", L"", on}}, on ? L"True" : L"False",
             [this](int i) { varDefault_ = i == 1 ? L"true" : L"false"; });
    } else {
      textInput("vars:default", {x, in.y + 24, 144, kInputH}, varDefault_, [this](const std::wstring& s) { varDefault_ = s; });
    }
    x += 154;
    std::wstring pl = tx("영구 저장 (persistent)");
    float pw = g.measure(pl, {13.5f}) + 30;
    checkbox({x, in.y + 24, pw, kInputH}, pl, varPersistent_, [this](bool v) { varPersistent_ = v; });
    x += pw + 10;
    std::wstring al = tx("변수 추가");
    float aw = g.measure(al, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 50;
    button({x, in.y + 24, aw, kInputH}, al, Btn::Primary, true, [this] {
      std::wstring name = Trim(varName_);
      if (name.empty()) return;
      Json value;
      if (varType_ == "boolean") value = Json::Bool(varDefault_ == L"true");
      else if (varType_ == "number") {
        double v = JV(Json::String(N(varDefault_))).num();  // Number(x) || 0
        value = Json::Number(std::isnan(v) ? 0 : v);
      } else value = Json::String(N(varDefault_));
      Json v = Json::Object();
      v.set("name", Json::String(N(name)));
      v.set("type", Json::String(varType_));
      v.set("defaultValue", value);
      v.set("persistent", Json::Bool(varPersistent_));
      Json& list = array("variables");
      bool replaced = false;
      for (Json& x2 : list.items())
        if (x2["name"].str() == N(name)) {
          x2 = v;
          replaced = true;
        }
      if (!replaced) list.push(v);
      varName_.clear();
      touched();
      if (h_.toast) h_.toast(tx("변수 '{0}' 등록 완료", {name}));
    }, Glyph::Plus, true, 14);
    // list, two columns
    float top = in.y + kFieldH + 16;
    float cw = (in.w - 8) / 2;
    for (size_t i = 0; i < vars.size(); ++i) {
      const Json& v = vars[i];
      RectF r{in.x + (i % 2) * (cw + 8), top + (i / 2) * 46.0f, cw, 38};
      g.fillRound(r, theme::radiusInner, theme::paper);
      g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, theme::rule);
      float tx0 = r.x + 12;
      std::wstring nm = W(v["name"].str());
      float nw = g.measure(nm, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 2;
      g.text(nm, {tx0, r.y, nw, r.h}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent2);
      tx0 += nw + 8;
      if (v["persistent"].asBool()) {
        std::wstring b = tx("영구");
        float bw = g.measure(b, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 12;
        g.fillRound({tx0, r.y + 9, bw, 20}, 4, theme::accentSoft);
        g.text(b, {tx0, r.y + 9, bw, 20}, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent, TextAlign::Center);
        tx0 += bw + 8;
      }
      std::wstring type = W(v["type"].str());
      float tw = g.measure(type, {12.5f}) + 2;
      g.text(type, {tx0, r.y, tw, r.h}, {12.5f}, theme::muted);
      tx0 += tw + 8;
      // String(v.defaultValue)
      const Json& dv = v["defaultValue"];
      std::wstring dvs = dv.isString() ? W(dv.asString()) : dv.isNumber() ? W(FormatJsNumber(dv.asNumber())) : dv.type() == Json::Type::Bool ? (dv.asBool() ? L"true" : L"false") : L"null";
      g.text(tx("기본값") + L" " + dvs, {tx0, r.y, r.right() - 40 - tx0, r.h}, {12.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::accent);
      std::string name = v["name"].str();
      iconButton({r.right() - 32, r.y + 7, 24, 24}, Glyph::Trash, theme::rose, true, [this, name] {
        auto& items = array("variables").items();
        items.erase(std::remove_if(items.begin(), items.end(), [&](const Json& x2) { return x2["name"].str() == name; }), items.end());
        touched();
      });
    }
  }

  // ---- Ren'Py System Messages (auto-localized + user customizable)
  {
    const auto& defs = AllSystemMessageDefs();
    const std::string lang = CurrentLanguage();
    const Json* smObj = st.find("systemMessages");
    int customCnt = 0;
    if (smObj && smObj->isObject()) {
      for (const auto& d : defs)
        if (!(*smObj)[d.key].str().empty()) ++customCnt;
    }

    float headerRowH = 34.0f;
    // When expanded: 2-col row for Yes/No + 11 single-row entries (each 18 label + 5 gap + 34 input + 10 gap = 67)
    float expandedH = sysMsgOpen_ ? (12.0f + 67.0f + static_cast<float>(defs.size() - 2) * 67.0f + 6.0f) : 0.0f;
    std::wstring aside = customCnt > 0
                             ? tx("앱 언어({0}) 기본 자동 적용 · 사용자 지정 {1}개", {W(lang), std::to_wstring(customCnt)})
                             : tx("앱 언어({0}) 기본 자동 적용 · 비워두면 자동 번역 사용", {W(lang)});
    RectF in = section(headerRowH + expandedH, Glyph::Languages, theme::sky,
                       tx("Ren'Py 시스템 확인 메시지 (종료·저장·불러오기 · 예/아니요)"), aside);

    std::wstring togLbl = sysMsgOpen_ ? tx("메시지 편집 접기") : tx("시스템 메시지 직접 편집 펼치기");
    float tw = g.measure(togLbl, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 42.0f;
    button({in.x, in.y, tw, 32.0f}, togLbl, Btn::Ghost, false, [this] { sysMsgOpen_ = !sysMsgOpen_; },
           sysMsgOpen_ ? Glyph::ChevronUp : Glyph::ChevronDown, true, 13.0f);
    if (customCnt > 0) {
      std::wstring rstLbl = tx("기본값으로 초기화");
      float rw = g.measure(rstLbl, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 36.0f;
      button({in.x + tw + 8.0f, in.y, rw, 32.0f}, rstLbl, Btn::Ghost, false, [this] {
        settings().erase("systemMessages");
        touched();
        if (h_.toast) h_.toast(tx("시스템 확인 메시지를 앱 언어 기본값으로 초기화했습니다."));
      }, Glyph::RotateCcw, true, 13.0f);
    }

    if (sysMsgOpen_) {
      auto setSysMsg = [this](const std::string& k, const std::wstring& s) {
        Json& sObj = settings();
        Json* m = sObj.find("systemMessages");
        if (!m || !m->isObject()) m = &sObj.set("systemMessages", Json::Object());
        std::string u8 = N(s);
        if (u8.empty()) m->erase(k);
        else m->set(k, Json::String(u8));
        touched();
      };
      float sy = in.y + headerRowH + 12.0f;
      // Row 0: Yes & No buttons side-by-side
      {
        auto cols = split({in.x, sy, in.w, 60.0f}, 2, 14);
        for (size_t i = 0; i < 2 && i < defs.size(); ++i) {
          const auto& d = defs[i];
          std::string keyStr = d.key;
          std::wstring cur = (smObj && smObj->isObject()) ? W((*smObj)[d.key].str()) : L"";
          std::wstring ph = W(DefaultSystemMessage(keyStr, lang));
          std::wstring lbl = tx(d.labelKo) + L"  |  " + W(d.originalEn);
          label({cols[i].x, sy, cols[i].w, 18.0f}, lbl);
          textInput("vars:sm:" + keyStr, {cols[i].x, sy + 23.0f, cols[i].w, kInputH}, cur,
                    [setSysMsg, keyStr](const std::wstring& s) { setSysMsg(keyStr, s); }, false, nullptr, ph);
        }
        sy += 67.0f;
      }
      // Rows 2..N: Each confirmation prompt ("게임 종료 안내 | Are you sure you want to quit?")
      for (size_t i = 2; i < defs.size(); ++i) {
        const auto& d = defs[i];
        std::string keyStr = d.key;
        std::wstring cur = (smObj && smObj->isObject()) ? W((*smObj)[d.key].str()) : L"";
        std::wstring ph = W(DefaultSystemMessage(keyStr, lang));
        std::wstring lbl = tx(d.labelKo) + L"  |  " + W(d.originalEn);
        label({in.x, sy, in.w, 18.0f}, lbl);
        textInput("vars:sm:" + keyStr, {in.x, sy + 23.0f, in.w, kInputH}, cur,
                  [setSysMsg, keyStr](const std::wstring& s) { setSysMsg(keyStr, s); }, false, nullptr, ph);
        sy += 67.0f;
      }
    }
  }

  // ---- Plugins
  {
    const Json& plugins = project()["plugins"];
    PluginManifest draftMf = ParsePluginManifest(N(plugCode_));
    float boxH = 14 + kInputH + 10 + 132 + 8 + 20 + 10 + kInputH + 14;
    float listH = 0;
    for (size_t i = 0; i < plugins.size(); ++i) listH += 64 + (i ? 8 : 0);
    RectF in = section(boxH + (plugins.size() ? 16 + listH : 0), Glyph::Puzzle, theme::accent, tx("로컬 플러그인 (파이썬 / Ren'Py 스크립트)"),
                       tx("헤더 지시어(# @rennode-node / # @rennode-gui-layer) 자동 인식"));
    RectF box{in.x, in.y, in.w, boxH};
    g.fillRound(box, theme::radiusInner, theme::paper);
    g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::rule);
    RectF inner{box.x + 14, box.y + 14, box.w - 28, 0};
    auto two = split({inner.x, inner.y, inner.w, kInputH}, 2, 10);
    textInput("vars:plugName", two[0], plugName_, [this](const std::wstring& s) { plugName_ = s; }, false, nullptr,
              draftMf.pluginName.empty() ? tx("플러그인 이름") : W(draftMf.pluginName) + L" " + tx("(헤더에서 자동 인식)"));
    textInput("vars:plugDesc", two[1], plugDesc_, [this](const std::wstring& s) { plugDesc_ = s; }, false, nullptr,
              draftMf.pluginDesc.empty() ? tx("설명") : W(draftMf.pluginDesc));
    textArea("vars:plugCode", {inner.x, inner.y + kInputH + 10, inner.w, 132}, plugCode_, [this](const std::wstring& s) { plugCode_ = s; }, true, true, 13.0f,
             19.5f);

    // Live header-directive detection status line
    float statusY = inner.y + kInputH + 10 + 132 + 8;
    bool hasDirectives = !draftMf.nodes.empty() || !draftMf.guiScreens.empty() || !draftMf.guiLayers.empty();
    std::wstring statusMsg;
    if (hasDirectives) {
      statusMsg = tx("헤더 자동 인식됨: ");
      bool first = true;
      if (!draftMf.nodes.empty()) {
        statusMsg += tx("노드 {0}개", {std::to_wstring(draftMf.nodes.size())});
        first = false;
      }
      if (!draftMf.guiScreens.empty()) {
        if (!first) statusMsg += L" · ";
        statusMsg += tx("GUI 화면 {0}개", {std::to_wstring(draftMf.guiScreens.size())});
        first = false;
      }
      if (!draftMf.guiLayers.empty()) {
        if (!first) statusMsg += L" · ";
        statusMsg += tx("GUI 레이어 {0}개", {std::to_wstring(draftMf.guiLayers.size())});
      }
    } else {
      statusMsg = tx("상단에 # @rennode-node / # @rennode-gui-layer 지시어를 붙이면 노드 목록·GUI 레이어가 자동 등록됩니다. (PLUGIN_GUIDELINE.md 참고)");
    }
    g.text(statusMsg, {inner.x, statusY, inner.w, 20}, {12.0f, hasDirectives ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL},
           hasDirectives ? theme::accent : theme::muted);

    float btnY = statusY + 20 + 10;
    std::wstring rl = tx("플러그인 등록 (game/plugins.rpy 통합)");
    float rw2 = g.measure(rl, {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 50;
    button({inner.x, btnY, rw2, kInputH}, rl, Btn::Primary, true, [this] {
      std::string codeU8 = N(plugCode_);
      PluginManifest mf = ParsePluginManifest(codeU8);
      std::wstring name = Trim(plugName_);
      if (name.empty() && !mf.pluginName.empty()) name = W(mf.pluginName);
      if (name.empty()) {
        if (h_.toast) h_.toast(tx("플러그인 이름을 입력하거나 상단에 # @rennode-plugin 지시어를 작성해주세요."));
        return;
      }
      std::wstring desc = Trim(plugDesc_);
      if (desc.empty()) desc = !mf.pluginDesc.empty() ? W(mf.pluginDesc) : tx("로컬 파이썬/렌파이 스크립트 플러그인");
      std::string author = !mf.pluginAuthor.empty() ? mf.pluginAuthor : "Local";

      Json p = Json::Object();
      p.set("id", Json::String("plug_" + Base36Now()));
      p.set("name", Json::String(N(name)));
      p.set("description", Json::String(N(desc)));
      p.set("author", Json::String(author));
      p.set("enabled", Json::Bool(true));
      p.set("code", Json::String(codeU8));
      array("plugins").push(p);
      int addedLayers = SyncPluginGuiLayers(project(), p);
      plugName_.clear();
      plugDesc_.clear();
      touched();
      if (h_.toast) {
        if (!mf.nodes.empty() || addedLayers > 0) {
          h_.toast(tx("플러그인 '{0}' 등록 완료 (노드 {1}개 · GUI 레이어 {2}개 자동 등록)",
                      {name, std::to_wstring(mf.nodes.size()), std::to_wstring(addedLayers)}));
        } else {
          h_.toast(tx("로컬 플러그인이 추가되었습니다."));
        }
      }
    }, Glyph::Plus, true, 14);

    std::wstring exLbl = tx("예시 플러그인 불러오기 (노드 + GUI 버튼)");
    float exW = g.measure(exLbl, {13.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 36;
    button({inner.x + rw2 + 10, btnY, exW, kInputH}, exLbl, Btn::Ghost, false, [this] {
      if (editor_ && editor_->active() && editor_->key().rfind("vars:", 0) == 0) editor_->end();
      plugCode_ = SamplePluginTemplateText();
      PluginManifest mf = ParsePluginManifest(N(plugCode_));
      plugName_ = W(mf.pluginName);
      plugDesc_ = W(mf.pluginDesc);
      if (invalidate_) invalidate_();
      if (h_.toast) h_.toast(tx("예시 플러그인 코드를 입력했습니다. [플러그인 등록]을 눌러 적용하세요."));
    }, Glyph::Sparkles, true, 13);

    float y = box.bottom() + 16;
    for (const Json& pl : plugins.items()) {
      RectF r{in.x, y, in.w, 64};
      y += 72;
      g.fillRound(r, theme::radiusInner, theme::paper);
      g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, theme::rule);
      std::string id = pl["id"].str();
      bool on = pl["enabled"].asBool();
      RectF cb{r.x + 12, r.y + 24, 16, 16};
      if (on) {
        g.fillRound(cb, 4, theme::accent);
        DrawGlyph(g, Glyph::Check, cb.x + 8, cb.y + 8, 12, theme::accentInk);
      } else {
        g.fillRound(cb, 4, theme::paper);
        g.strokeRound({cb.x + 0.5f, cb.y + 0.5f, 15, 15}, 4, theme::ruleStrong);
      }
      PluginManifest pmf = ParsePluginManifest(pl["code"].str(), id, pl["name"].str());
      float badgeLeft = r.right() - 48;
      if (!pmf.guiLayers.empty()) {
        std::wstring b = tx("GUI 레이어 {0}", {std::to_wstring(pmf.guiLayers.size())});
        float bw = g.measure(b, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 14;
        RectF br{badgeLeft - bw, r.y + 12, bw, 20};
        g.fillRound(br, 4, theme::accent2Soft);
        g.text(b, br, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent2, TextAlign::Center);
        badgeLeft = br.x - 6;
      }
      if (!pmf.nodes.empty()) {
        std::wstring b = tx("노드 {0}", {std::to_wstring(pmf.nodes.size())});
        float bw = g.measure(b, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 14;
        RectF br{badgeLeft - bw, r.y + 12, bw, 20};
        g.fillRound(br, 4, theme::accentSoft);
        g.text(b, br, {11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent, TextAlign::Center);
        badgeLeft = br.x - 6;
      }
      g.text(W(pl["name"].str()), {r.x + 38, r.y + 12, std::max(40.0f, badgeLeft - (r.x + 44)), 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
      g.text(W(pl["description"].str()), {r.x + 38, r.y + 34, r.w - 90, 18}, {12.5f}, theme::muted);
      addHit({r.x, r.y, r.w - 50, r.h}, [this, id, on] {
        for (Json& x2 : array("plugins").items()) {
          if (x2["id"].str() == id) {
            x2.set("enabled", Json::Bool(!on));
            if (!on) SyncPluginGuiLayers(project(), x2);
          }
        }
        touched();
      });
      iconButton({r.right() - 40, r.y + 18, 28, 28}, Glyph::Trash, theme::rose, true, [this, id] {
        RemovePluginGuiLayers(project(), id);
        auto& items = array("plugins").items();
        items.erase(std::remove_if(items.begin(), items.end(), [&](const Json& x2) { return x2["id"].str() == id; }), items.end());
        touched();
      });
    }
  }
  contentH_ = y_ - startY + 24;
  g.popClip();
  if (contentH_ > bounds.h) {
    float th = std::max(28.0f, bounds.h * bounds.h / contentH_);
    float ty = bounds.y + (bounds.h - th) * (scroll_ / (contentH_ - bounds.h));
    g.fillRound({bounds.right() - 6, ty + 2, 4, th - 4}, 2, theme::ruleStrong);
  }
}

bool VariablesView::mouseDown(float x, float y) {
  if (!bounds_.contains(x, y)) return false;
  formMouseDown(x, y);
  return true;
}

bool VariablesView::wheel(float x, float y, float delta) {
  if (!bounds_.contains(x, y)) return false;
  scroll_ = std::max(0.0f, scroll_ - delta * 0.8f);
  return true;
}
