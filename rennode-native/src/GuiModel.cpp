#include "GuiModel.h"

#include <cctype>

#include "App.h"
#include "PluginManifest.h"
#include "ProjectDefaults.h"
#include "Utf.h"

const char* const kGameMenuIds[4] = {"history", "save", "load", "preferences"};

bool IsGameMenu(const std::string& screen) {
  for (const char* id : kGameMenuIds)
    if (screen == id) return true;
  return false;
}

std::wstring GameMenuLabel(const std::string& id) {
  if (id == "history") return tx("기록");
  if (id == "save") return tx("저장");
  if (id == "load") return tx("불러오기");
  if (id == "preferences") return tx("설정");
  return Widen(id);
}

namespace {
bool IsWordStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool IsWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
bool IsPlugin(const std::string& screen) { return screen.rfind("plugin:", 0) == 0; }

const Json& Null() {
  static const Json n;
  return n;
}
const Json& EmptyArray() {
  static const Json a = Json::Array();
  return a;
}

// Child object/array of `parent`, created (with `fresh`) when missing or of another type.
Json& Ensure(Json& parent, std::string_view key, Json fresh) {
  Json* c = parent.find(key);
  if (c && c->type() == fresh.type()) return *c;
  return parent.set(key, std::move(fresh));
}

bool Truthy(const Json& j) {
  switch (j.type()) {
    case Json::Type::Bool: return j.asBool();
    case Json::Type::Number: return j.asNumber() != 0;
    case Json::Type::String: return !j.asString().empty();
    case Json::Type::Null: return false;
    default: return true;
  }
}
int Visibility(const Json& v) { return v.type() == Json::Type::Bool ? (v.asBool() ? 1 : 0) : -1; }

GuiElement LayerElement(const Json& l) {
  ElementKind kind = KindOf(l["kind"].str());
  std::string name = l["name"].str();
  GuiElement e;
  e.id = "layer:" + l["id"].str();
  e.label = name.empty() ? KindLabel(kind) : Widen(name);
  e.kind = kind;
  e.box = {l["x"].asNumber(), l["y"].asNumber(), l["w"].asNumber(), l["h"].asNumber()};
  e.visible = Visibility(l["visible"]);
  e.custom = true;
  return e;
}

GuiElement ButtonElement(const Json& b, std::wstring label, int visible) {
  GuiElement e;
  e.id = "btn:" + b["id"].str();
  e.label = std::move(label);
  e.kind = ElementKind::Button;
  e.box = {b["x"].asNumber(), b["y"].asNumber(), b["w"].asNumber(), b["h"].asNumber()};
  e.visible = visible;
  return e;
}

GuiElement Fixed(const char* id, const char* label, ElementKind kind, const Json& box, int visible = -1) {
  GuiElement e;
  e.id = id;
  e.label = tx(label);
  e.kind = kind;
  e.box = BoxOf(box);
  e.visible = visible;
  return e;
}

// Sets x/y (and w/h when the box has them) on a layer or button object.
void PlaceItem(Json& item, const GuiBox& box) {
  item.set("x", Json::Number(box.x));
  item.set("y", Json::Number(box.y));
  if (box.w) item.set("w", Json::Number(*box.w));
  if (box.h) item.set("h", Json::Number(*box.h));
}

Json* ItemById(Json* list, const std::string& id) {
  if (!list || !list->isArray()) return nullptr;
  for (Json& it : list->items())
    if (it["id"].str() == id) return &it;
  return nullptr;
}
}  // namespace

std::vector<PluginScreen> PluginScreens(const Json& project) {
  std::vector<PluginScreen> out;
  for (const Json& pl : project["plugins"].items()) {
    if (!pl["enabled"].asBool()) continue;
    const std::string pid = pl["id"].str();
    const std::string pname = pl["name"].str();
    const std::string code = pl["code"].str();

    // 1. Explicit `# @rennode-gui-screen` header directives (with optional friendly label)
    PluginManifest mf = ParsePluginManifest(code, pid, pname);
    auto hasScreen = [&](const std::string& sc) {
      for (const auto& existing : out)
        if (existing.pluginId == pid && existing.screen == sc) return true;
      return false;
    };
    for (const auto& gs : mf.guiScreens) {
      if (!gs.name.empty() && !hasScreen(gs.name)) {
        out.push_back({pid, pname, gs.name, gs.label});
      }
    }

    // 2. Auto-detect any `screen <name>` statements in the plugin code (backward compatible)
    size_t pos = 0;
    while (pos <= code.size()) {
      size_t eol = code.find('\n', pos);
      if (eol == std::string::npos) eol = code.size();
      std::string_view line(code.data() + pos, eol - pos);
      if (line.rfind("screen", 0) == 0) {
        size_t i = 6, ws = i;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r' || line[i] == '\f' || line[i] == '\v')) ++i;
        if (i > ws && i < line.size() && IsWordStart(line[i])) {
          size_t s = i;
          while (i < line.size() && IsWord(line[i])) ++i;
          std::string sc(line.substr(s, i - s));
          if (!hasScreen(sc)) out.push_back({pid, pname, sc, ""});
        }
      }
      pos = eol + 1;
    }
  }
  return out;
}

std::vector<ScreenTab> ScreenTabs(const Json& project) {
  std::vector<ScreenTab> tabs = {{"title", tx("타이틀")}, {"say", tx("대화")}};
  for (const char* id : kGameMenuIds) tabs.push_back({id, GameMenuLabel(id)});
  for (const PluginScreen& ps : PluginScreens(project))
    tabs.push_back({"plugin:" + ps.screen, Widen(ps.pluginName + " · " + (ps.label.empty() ? ps.screen : ps.label)), true});
  return tabs;
}

std::wstring KindLabel(ElementKind k) {
  switch (k) {
    case ElementKind::Image: return tx("이미지");
    case ElementKind::Text: return tx("텍스트");
    case ElementKind::Button: return tx("버튼");
    case ElementKind::Area: return tx("영역");
    case ElementKind::Plugin: return tx("플러그인");
  }
  return L"";
}

ElementKind KindOf(const std::string& k) {
  if (k == "text") return ElementKind::Text;
  if (k == "button") return ElementKind::Button;
  if (k == "plugin") return ElementKind::Plugin;
  return ElementKind::Image;
}

GuiBox BoxOf(const Json& box) {
  GuiBox b{box["x"].asNumber(), box["y"].asNumber(), std::nullopt, std::nullopt};
  if (box["w"].isNumber()) b.w = box["w"].asNumber();
  if (box["h"].isNumber()) b.h = box["h"].asNumber();
  return b;
}

Json BoxJson(const GuiBox& box) {
  Json j = Json::Object();
  j.set("x", Json::Number(box.x));
  j.set("y", Json::Number(box.y));
  if (box.w) j.set("w", Json::Number(*box.w));
  if (box.h) j.set("h", Json::Number(*box.h));
  return j;
}

const Json& GuidesOf(const Json& preset, const std::string& screen) {
  const Json& g = preset["guides"][screen];
  return g.isArray() ? g : EmptyArray();
}

Json& GuidesFor(Json& preset, const std::string& screen) { return Ensure(Ensure(preset, "guides", Json::Object()), screen, Json::Array()); }

const Json& LayersOf(const Json& preset, const std::string& screen) {
  const Json* l = &Null();
  if (screen == "title") l = &preset["title"]["layers"];
  else if (screen == "say") l = &preset["layers"];
  else if (IsPlugin(screen)) l = &preset["pluginLayers"][screen.substr(7)];
  else if (IsGameMenu(screen)) l = &preset["gameMenus"][screen]["layers"];
  return l->isArray() ? *l : EmptyArray();
}

Json* LayersFor(Json& preset, const std::string& screen) {
  if (screen == "title") return &Ensure(Ensure(preset, "title", Json::Object()), "layers", Json::Array());
  if (screen == "say") return &Ensure(preset, "layers", Json::Array());
  if (IsPlugin(screen)) return &Ensure(Ensure(preset, "pluginLayers", Json::Object()), screen.substr(7), Json::Array());
  if (IsGameMenu(screen)) {
    Json* gm = Ensure(preset, "gameMenus", Json::Object()).find(screen);
    return gm ? &Ensure(*gm, "layers", Json::Array()) : nullptr;
  }
  return nullptr;
}

const Json& ButtonsOf(const Json& preset, const std::string& screen) {
  const Json* b = &Null();
  if (screen == "title") b = &preset["title"]["buttons"];
  else if (screen == "say") b = &preset["quickButtons"];
  else if (IsGameMenu(screen)) b = &preset["gameMenus"][screen]["buttons"];
  return b->isArray() ? *b : EmptyArray();
}

Json* ButtonsFor(Json& preset, const std::string& screen) {
  if (screen == "title") return &Ensure(Ensure(preset, "title", Json::Object()), "buttons", Json::Array());
  if (screen == "say") return &Ensure(preset, "quickButtons", Json::Array());
  if (IsGameMenu(screen)) {
    Json* gm = Ensure(preset, "gameMenus", Json::Object()).find(screen);
    return gm ? &Ensure(*gm, "buttons", Json::Array()) : nullptr;
  }
  return nullptr;
}

std::vector<GuiElement> ElementsOf(const Json& preset, const std::string& screen) {
  std::vector<GuiElement> out;
  auto addLayers = [&] {
    for (const Json& l : LayersOf(preset, screen).items()) out.push_back(LayerElement(l));
  };
  if (screen == "title") {
    const Json& t = preset["title"];
    if (Truthy(t["logoImagePath"])) out.push_back(Fixed("logo", "로고", ElementKind::Image, t["logoBox"]));
    out.push_back(Fixed("text", "게임 제목", ElementKind::Text, t["titlePos"], Visibility(t["showTitleText"])));
    if (Truthy(t["subtitleText"])) out.push_back(Fixed("subtitle", "부제목", ElementKind::Text, t["subtitlePos"], Visibility(t["showTitleText"])));
    // visible: showTitleText && showVersion (undefined when either is missing, like the TS expression)
    int ver = Visibility(t["showTitleText"]);
    if (ver == 1) ver = Visibility(t["showVersion"]);
    out.push_back(Fixed("version", "버전", ElementKind::Text, t["versionPos"], ver));
    for (const Json& b : t["buttons"].items()) out.push_back(ButtonElement(b, Widen(b["label"].str()), Visibility(b["visible"])));
    addLayers();
    return out;
  }
  if (screen == "say") {
    Json L = preset["layout"].isObject() ? preset["layout"] : CreateDefaultUiLayout();
    out.push_back(Fixed("textbox", "대사창", ElementKind::Image, L["textbox"]));
    out.push_back(Fixed("namebox", "이름표", ElementKind::Image, L["namebox"]));
    out.push_back(Fixed("dialogue", "대사 텍스트", ElementKind::Text, L["dialogue"]));
    out.push_back(Fixed("choices", "선택지", ElementKind::Area, L["choices"]));
    const Json& showQuick = preset["text"]["showQuickMenu"];
    for (const Json& b : preset["quickButtons"].items()) {
      // visible: b.visible && showQuickMenu !== false
      int v = Visibility(b["visible"]);
      if (v == 1 && showQuick.type() == Json::Type::Bool && !showQuick.asBool()) v = 0;
      out.push_back(ButtonElement(b, tx("퀵 메뉴 · {0}", {Widen(b["label"].str())}), v));
    }
    addLayers();
    return out;
  }
  if (IsPlugin(screen) || !IsGameMenu(screen)) {
    addLayers();
    return out;
  }
  const Json& gm = preset["gameMenus"][screen];
  GuiElement title = Fixed("title", "화면 제목", ElementKind::Text, gm["titlePos"], Visibility(gm["showTitle"]));
  if (screen == "history" && gm["historyMode"].str() == "overlay") {
    if (gm["panel"].isObject()) {
      out.push_back(Fixed("panel", "기록 창", ElementKind::Image, gm["panel"]));
    } else {
      GuiElement p;
      p.id = "panel";
      p.label = tx("기록 창");
      p.kind = ElementKind::Image;
      p.box = {0.12, 0.08, 0.76, 0.8};
      out.push_back(p);
    }
    out.push_back(title);
    out.push_back(Fixed("content", "기록 내용", ElementKind::Area, gm["content"]));
    for (const Json& b : gm["buttons"].items())
      if (b["id"].str() == "nav_return") out.push_back(ButtonElement(b, Widen(b["label"].str()), Visibility(b["visible"])));
    addLayers();
    return out;
  }
  out.push_back(title);
  out.push_back(Fixed("content", "내용 영역", ElementKind::Area, gm["content"]));
  if (screen == "save" || screen == "load") {
    Json fs = gm["slots"].isObject() ? gm["slots"] : CreateDefaultFileSlots();
    out.push_back(Fixed("slot:thumb", "슬롯 · 썸네일", ElementKind::Area, fs["thumb"]));
    out.push_back(Fixed("slot:time", "슬롯 · 저장 시각", ElementKind::Text, fs["timeBox"]));
    out.push_back(Fixed("slot:name", "슬롯 · 저장 이름", ElementKind::Text, fs["nameBox"], Visibility(fs["showName"])));
  }
  for (const Json& b : gm["buttons"].items()) out.push_back(ButtonElement(b, Widen(b["label"].str()), Visibility(b["visible"])));
  addLayers();
  return out;
}

void ApplyBox(Json& preset, const std::string& screen, const std::string& id, const GuiBox& box) {
  if (id.rfind("layer:", 0) == 0) {
    if (Json* l = ItemById(LayersFor(preset, screen), id.substr(6))) PlaceItem(*l, box);
    return;
  }
  if (id.rfind("btn:", 0) == 0) {
    if (Json* b = ItemById(ButtonsFor(preset, screen), id.substr(4))) PlaceItem(*b, box);
    return;
  }
  if (screen == "title") {
    const char* field = id == "logo" ? "logoBox" : id == "text" ? "titlePos" : id == "subtitle" ? "subtitlePos" : id == "version" ? "versionPos" : nullptr;
    if (field) Ensure(preset, "title", Json::Object()).set(field, BoxJson(box));
    return;
  }
  if (screen == "say") {
    if (id != "textbox" && id != "namebox" && id != "dialogue" && id != "choices") return;
    if (!preset["layout"].isObject()) preset.set("layout", CreateDefaultUiLayout());
    preset.find("layout")->set(id, BoxJson(box));
    return;
  }
  if (!IsGameMenu(screen)) return;
  Json* gm = Ensure(preset, "gameMenus", Json::Object()).find(screen);
  if (!gm) return;
  if (IsSlotPart(id)) {
    const char* part = id == "slot:thumb" ? "thumb" : id == "slot:time" ? "timeBox" : id == "slot:name" ? "nameBox" : nullptr;
    if (!part) return;
    if (!(*gm)["slots"].isObject()) gm->set("slots", CreateDefaultFileSlots());
    gm->find("slots")->set(part, BoxJson(box));
    return;
  }
  const char* field = id == "title" ? "titlePos" : id == "content" ? "content" : id == "panel" ? "panel" : nullptr;
  if (field) gm->set(field, BoxJson(box));
}

void ApplyVisible(Json& preset, const std::string& screen, const std::string& id, bool visible) {
  if (id.rfind("layer:", 0) == 0) {
    if (Json* l = ItemById(LayersFor(preset, screen), id.substr(6))) l->set("visible", Json::Bool(visible));
    return;
  }
  if (id.rfind("btn:", 0) == 0) {
    if (Json* b = ItemById(ButtonsFor(preset, screen), id.substr(4))) b->set("visible", Json::Bool(visible));
    return;
  }
  if (screen == "title") {
    if (id == "text" || id == "subtitle") {
      Ensure(preset, "title", Json::Object()).set("showTitleText", Json::Bool(visible));
      return;
    }
    if (id == "version") {
      Ensure(preset, "title", Json::Object()).set("showVersion", Json::Bool(visible));
      return;
    }
  }
  if (IsGameMenu(screen) && id == "title") {
    if (Json* gm = Ensure(preset, "gameMenus", Json::Object()).find(screen)) gm->set("showTitle", Json::Bool(visible));
    return;
  }
  if (id == "slot:name" && (screen == "save" || screen == "load")) {
    Json* gm = Ensure(preset, "gameMenus", Json::Object()).find(screen);
    if (!gm) return;
    if (!(*gm)["slots"].isObject()) gm->set("slots", CreateDefaultFileSlots());
    gm->find("slots")->set("showName", Json::Bool(visible));
  }
}
