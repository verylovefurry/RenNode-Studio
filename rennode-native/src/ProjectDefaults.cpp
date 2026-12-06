#include "ProjectDefaults.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

#include "App.h"
#include "Js.h"

namespace {
using KV = std::pair<const char*, Json>;

Json Obj(std::initializer_list<KV> members) {
  Json o = Json::Object();
  for (const auto& m : members) o.set(m.first, m.second);
  return o;
}
Json S(std::string_view s) { return Json::String(std::string(s)); }
Json Num(double v) { return Json::Number(v); }
Json B(bool v) { return Json::Bool(v); }
Json Box(double x, double y) { return Obj({{"x", Num(x)}, {"y", Num(y)}}); }
Json Box(double x, double y, double w, double h) { return Obj({{"x", Num(x)}, {"y", Num(y)}, {"w", Num(w)}, {"h", Num(h)}}); }

// { ...target, ...src }: keys already in target keep their place and take src's value.
void Spread(Json& target, const Json& src) {
  for (const auto& m : src.members()) target.set(m.first, m.second);
}
double JsLength(const std::string& s) { return static_cast<double>(ToUtf16(s).size()); }
double Round3(double v) { return Round(v * 1000) / 1000; }

Json Button(const std::string& id, const std::string& label, double x, double y, bool visible = true) {
  return Obj({{"id", S(id)}, {"label", S(label)}, {"visible", B(visible)}, {"x", Num(x)}, {"y", Num(y)}, {"w", Num(0.1)}, {"h", Num(0.05)}, {"idleImage", S("")}, {"hoverImage", S("")}});
}

const char* const kGameMenuIds[] = {"history", "save", "load", "preferences"};
std::string GameMenuLabel(const std::string& id) {
  if (id == "history") return TrU8("기록");
  if (id == "save") return TrU8("저장");
  if (id == "load") return TrU8("불러오기");
  return TrU8("설정");
}

// layoutTitleButtons(buttons, origin, direction, fontSize)
Json LayoutTitleButtons(const Json& buttons, JV origin, const std::string& direction, double fontSize) {
  double x = origin["x"].num(), y = origin["y"].num();
  Json out = Json::Array();
  for (const Json& b : buttons.items()) {
    JV bv(b);
    Json placed = Button(bv["id"].str(), bv["label"].str(), Round3(x), Round3(y), bv["visible"].truthy());
    placed.set("id", b["id"]);  // `{ ...button(...), id: b.id }` keeps the id position
    out.push(std::move(placed));
    if (bv["visible"].truthy()) {
      if (direction == "horizontal") x += (JsLength(bv["label"].str()) * fontSize * 1.1 + 36) / 1280;
      else y += (fontSize * 1.6) / 720;
    }
  }
  return out;
}

Json MigrateTitleScreen(const Json* raw, const std::string& gameTitle) {
  Json base = CreateDefaultTitleScreen(gameTitle);
  if (!raw || !JV(raw).truthy()) return base;
  Json merged = base;
  Spread(merged, *raw);
  JV r(raw);
  if (!r["titlePos"].truthy() && r["titleXAlign"].isNum() && r["titleYAlign"].isNum()) {
    double x = std::max(0.0, std::min(0.9, r["titleXAlign"].num() - 0.32));
    double y = std::max(0.0, std::min(0.9, r["titleYAlign"].num() - 0.18));
    merged.set("titlePos", Box(x, y));
    merged.set("subtitlePos", Box(x, std::min(0.95, y + 0.1)));
    merged.set("versionPos", Box(x, std::min(0.97, y + 0.15)));
  }
  if (!r["menuPos"].truthy() && r["menuLayout"].truthy()) {
    merged.set("menuDirection", S(r["menuLayout"].is("bottom") ? "horizontal" : "vertical"));
    merged.set("menuPos", r["menuLayout"].is("center")  ? Box(0.42, 0.42)
                          : r["menuLayout"].is("right") ? Box(0.8, 0.38)
                          : r["menuLayout"].is("bottom") ? Box(0.2, 0.88)
                                                          : Box(0.06, 0.4));
  }
  if (!merged["layers"].isArray()) merged.set("layers", Json::Array());
  const Json& buttons = merged["buttons"];
  bool needsLayout = std::any_of(buttons.items().begin(), buttons.items().end(), [](const Json& b) { return !b["x"].isNumber(); });
  if (needsLayout) {
    Json laid = LayoutTitleButtons(buttons, JV(merged["menuPos"]), merged["menuDirection"].str(), OrNum(JV(merged["menuFontSize"]), 24));
    merged.set("buttons", std::move(laid));
  }
  return merged;
}

// fillButton(b): defaults first, then the button's own fields.
Json FillButton(const Json& b) {
  Json out = Obj({{"visible", B(true)}, {"x", Num(0)}, {"y", Num(0)}, {"w", Num(0.1)}, {"h", Num(0.05)}, {"idleImage", S("")}, {"hoverImage", S("")}});
  Spread(out, b);
  return out;
}
}  // namespace

Json CreateDefaultFontSettings() { return Obj({{"global", S("")}, {"dialogue", S("")}, {"name", S("")}, {"ui", S("")}, {"title", S("")}}); }

Json CreateDefaultUiLayout() {
  return Obj({{"textbox", Box(0, 0.743, 1, 0.257)}, {"namebox", Box(0.16, 0.705)}, {"dialogue", Obj({{"x", Num(0.21)}, {"y", Num(0.81)}, {"w", Num(0.58)}})}, {"choices", Obj({{"x", Num(0.5)}, {"y", Num(0.42)}, {"w", Num(0.62)}})}});
}

Json CreateDefaultQuickButtons(double centerX, double bottomY) {
  struct Item {
    const char* id;
    std::string label;
    bool visible;
  };
  Item items[] = {{"q_rollback", TrU8("되감기"), true}, {"q_history", TrU8("기록"), true}, {"q_skip", TrU8("스킵"), true}, {"q_auto", TrU8("자동"), true},
                  {"q_save", TrU8("저장"), true},       {"q_load", TrU8("불러오기"), false}, {"q_prefs", TrU8("설정"), true}};
  double total = 0;
  for (const auto& it : items) total += JsLength(it.label) * 14 + 22;
  double x = centerX * 1280 - total / 2;
  Json out = Json::Array();
  for (const auto& it : items) {
    out.push(Button(it.id, it.label, Round((x / 1280) * 1000) / 1000, bottomY - 0.03, it.visible));
    x += JsLength(it.label) * 14 + 22;
  }
  return out;
}

Json CreateDefaultQuickStyle() { return Obj({{"color", S("#aaaaaa")}, {"hoverColor", S("#ffffff")}, {"size", Num(14)}}); }

Json CreateDefaultNavButtons() {
  std::pair<const char*, std::string> items[] = {{"nav_history", TrU8("기록")}, {"nav_save", TrU8("저장")}, {"nav_load", TrU8("불러오기")}, {"nav_prefs", TrU8("설정")},
                                                 {"nav_main", TrU8("타이틀로")}, {"nav_about", TrU8("정보")}, {"nav_help", TrU8("도움말")}, {"nav_quit", TrU8("종료")}};
  Json out = Json::Array();
  int i = 0;
  for (const auto& it : items) out.push(Button(it.first, it.second, 0.04, Round((0.3 + i++ * 0.05) * 1000) / 1000));
  out.push(Button("nav_return", TrU8("돌아가기"), 0.04, 0.9));
  return out;
}

Json CreateDefaultFileSlots() {
  return Obj({{"layout", S("grid3x2")},
              {"slotW", Num(0.215)},
              {"slotH", Num(0.275)},
              {"spacing", Num(18)},
              {"listCount", Num(10)},
              {"idleImage", S("assets/gui/button/slot_idle_background.png")},
              {"hoverImage", S("assets/gui/button/slot_hover_background.png")},
              {"thumb", Box(0.05, 0.06, 0.9, 0.68)},
              {"timeBox", Box(0.05, 0.78)},
              {"nameBox", Box(0.05, 0.89)},
              {"textColor", S("#cccccc")},
              {"textSize", Num(14)},
              {"showName", B(true)}});
}

Json CreateDefaultGameMenu(const std::string& id) {
  Json gm = Obj({{"background", S("assets/gui/main_menu.jpg")},
                 {"overlay", S("assets/gui/overlay/game_menu.png")},
                 {"useOverlay", B(true)},
                 {"showTitle", B(true)},
                 {"titleText", S(GameMenuLabel(id))},
                 {"titlePos", Box(0.04, 0.04)},
                 {"titleColor", S("#99ccff")},
                 {"titleSize", Num(32)},
                 {"content", Box(0.27, 0.1, 0.7, 0.83)},
                 {"buttons", CreateDefaultNavButtons()},
                 {"buttonStyle", Obj({{"color", S("#888888")}, {"hoverColor", S("#ffffff")}, {"size", Num(22)}})},
                 {"layers", Json::Array()}});
  if (id == "history") {
    gm.set("historyMode", S("menu"));
    gm.set("panel", Box(0.12, 0.08, 0.76, 0.8));
    gm.set("panelColor", S("#000000b3"));
    gm.set("panelImage", S(""));
  }
  if (id == "save" || id == "load") gm.set("slots", CreateDefaultFileSlots());
  return gm;
}

Json CreateDefaultGameMenus() {
  Json o = Json::Object();
  for (const char* id : kGameMenuIds) o.set(id, CreateDefaultGameMenu(id));
  return o;
}

Json CreateDefaultTitleScreen() { return CreateDefaultTitleScreen(TrU8("새 비주얼 노벨")); }

Json CreateDefaultTitleScreen(const std::string& gameTitle) {
  Json titleButtons = Json::Array();
  std::pair<const char*, std::string> items[] = {{"start", TrU8("시작하기")}, {"load", TrU8("불러오기")}, {"preferences", TrU8("환경설정")},
                                                 {"about", TrU8("정보")},      {"help", TrU8("도움말")},     {"quit", TrU8("종료")}};
  for (const auto& it : items) titleButtons.push(Obj({{"id", S(it.first)}, {"label", S(it.second)}, {"visible", B(true)}}));
  Json origin = Box(0.06, 0.4);
  return Obj({{"backgroundPath", S("assets/gui/main_menu.jpg")},
              {"overlayPath", S("assets/gui/overlay/main_menu.png")},
              {"useOverlay", B(true)},
              {"logoImagePath", S("")},
              {"showTitleText", B(true)},
              {"titleText", S(gameTitle)},
              {"subtitleText", S("")},
              {"showVersion", B(true)},
              {"titleColor", S("#ffffff")},
              {"titleSize", Num(52)},
              {"subtitleSize", Num(22)},
              {"menuTextColor", S("#cbd5e1")},
              {"menuHoverColor", S("#ffffff")},
              {"menuFontSize", Num(24)},
              {"buttonIdleImage", S("assets/gui/button/idle_background.png")},
              {"buttonHoverImage", S("assets/gui/button/hover_background.png")},
              {"mainMenuBgmId", S("")},
              {"buttons", LayoutTitleButtons(titleButtons, JV(origin), "vertical", 24)},
              {"logoBox", Box(0.62, 0.2, 0.3, 0.2)},
              {"titlePos", Box(0.6, 0.66)},
              {"subtitlePos", Box(0.6, 0.76)},
              {"versionPos", Box(0.6, 0.81)},
              {"menuPos", Box(0.06, 0.4)},
              {"menuDirection", S("vertical")},
              {"layers", Json::Array()}});
}

Json CreateDefaultGuiPreset() {
  return Obj({{"id", S("preset_renpy_default")},
              {"name", S(TrU8("Ren'Py 기본 GUI (Tutorial)"))},
              {"description", S(TrU8("Ren'Py 8.6.1 tutorial/game/gui 공식 이미지 기반 기본 UI"))},
              {"author", S("Ren'Py Official")},
              {"version", S("8.6.1")},
              {"isBuiltinBase", B(true)},
              {"slots", Obj({{"textbox", S("assets/gui/textbox.png")},
                             {"namebox", S("assets/gui/namebox.png")},
                             {"choiceIdle", S("assets/gui/button/choice_idle_background.png")},
                             {"choiceHover", S("assets/gui/button/choice_hover_background.png")},
                             {"nvl", S("assets/gui/nvl.png")},
                             {"frame", S("assets/gui/frame.png")},
                             {"mainMenuBg", S("assets/gui/main_menu.jpg")},
                             {"mainMenuOverlay", S("assets/gui/overlay/main_menu.png")},
                             {"gameMenuOverlay", S("assets/gui/overlay/game_menu.png")},
                             {"notifyBg", S("assets/gui/notify.png")}})},
              {"text", Obj({{"dialogueColor", S("#ffffff")},
                            {"nameColor", S("#99ccff")},
                            {"choiceColor", S("#cccccc")},
                            {"choiceHoverColor", S("#ffffff")},
                            {"dialogueSize", Num(22)},
                            {"nameSize", Num(30)},
                            {"choiceSize", Num(22)},
                            {"showQuickMenu", B(true)}})},
              {"layout", CreateDefaultUiLayout()},
              {"layers", Json::Array()},
              {"quickButtons", CreateDefaultQuickButtons()},
              {"quickStyle", CreateDefaultQuickStyle()},
              {"title", CreateDefaultTitleScreen()},
              {"gameMenus", CreateDefaultGameMenus()},
              {"pluginLayers", Json::Object()}});
}

Json CreateStarGuiPreset() {
  Json p = CreateDefaultGuiPreset();
  Json slots = p["slots"];
  slots.set("textbox", S("assets/gui/startextbox.png"));
  p.set("id", S("preset_renpy_star"));
  p.set("name", S(TrU8("별빛 대화창 GUI (Tutorial 변형)")));
  p.set("description", S(TrU8("tutorial/game/gui/startextbox.png 이미지를 활용한 연출용 UI 프리셋")));
  p.set("isBuiltinBase", B(false));
  p.set("slots", slots);
  p.set("text", Obj({{"dialogueColor", S("#fef3c7")},
                     {"nameColor", S("#fcd34d")},
                     {"choiceColor", S("#e2e8f0")},
                     {"choiceHoverColor", S("#fde68a")},
                     {"dialogueSize", Num(23)},
                     {"nameSize", Num(30)},
                     {"choiceSize", Num(22)},
                     {"showQuickMenu", B(true)}}));
  return p;
}

Json CreateDefaultScriptFile() { return Obj({{"id", S("script_main")}, {"fileName", S("script.rpy")}, {"title", S(TrU8("메인 스크립트"))}}); }

Json CreateScriptStartNode(const std::string& scriptId, const std::string& title) {
  return Obj({{"id", S("n_sstart_" + scriptId)}, {"type", S("scriptStart")}, {"position", Box(80, 80)}, {"data", Obj({{"title", S(title)}})}, {"scriptId", S(scriptId)}});
}

Json CreateBlankProject(const std::string& id, const std::string& name, const std::string& updatedAt, const std::string& sdkPath) {
  Json preset = CreateDefaultGuiPreset();
  preset.set("title", CreateDefaultTitleScreen(name));
  Json script = CreateDefaultScriptFile();
  std::string sid = script["id"].str();
  Json nodes = Json::Array();
  nodes.push(Obj({{"id", S("n_start")}, {"type", S("start")}, {"position", Box(80, 180)}, {"data", Obj({{"labelName", S("start")}, {"title", S(TrU8("게임 시작"))}, {"isEntry", B(true)}})}, {"scriptId", S(sid)}}));
  nodes.push(Obj({{"id", S("n_dlg1")},
                  {"type", S("dialogue")},
                  {"position", Box(380, 180)},
                  {"data", Obj({{"speakerId", Json()}, {"text", S(TrU8("여기에 첫 번째 대사를 입력해보세요.\n@를 누르면 텍스트 효과, #을 누르면 윈도우 태그를 선택할 수 있습니다."))}})},
                  {"scriptId", S(sid)}}));
  nodes.push(Obj({{"id", S("n_end")}, {"type", S("end")}, {"position", Box(700, 180)}, {"data", Obj({{"endingTitle", S(TrU8("엔딩"))}})}, {"scriptId", S(sid)}}));
  std::string alnum;
  for (char c : id)
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) alnum += c;
  std::string tail = alnum.size() > 8 ? alnum.substr(alnum.size() - 8) : alnum;
  Json edges = Json::Array();
  edges.push(Obj({{"id", S("e1")}, {"source", S("n_start")}, {"target", S("n_dlg1")}}));
  edges.push(Obj({{"id", S("e2")}, {"source", S("n_dlg1")}, {"target", S("n_end")}}));
  Json scripts = Json::Array();
  scripts.push(script);
  Json presets = Json::Array();
  std::string presetId = preset["id"].str();
  presets.push(std::move(preset));
  return Obj({{"id", S(id)},
              {"name", S(name)},
              {"updatedAt", S(updatedAt)},
              {"settings", Obj({{"gameTitle", S(name)},
                                {"buildName", S("VN_" + (tail.empty() ? std::string("Game") : tail))},
                                {"version", S("1.0.0")},
                                {"resolutionWidth", Num(1280)},
                                {"resolutionHeight", Num(720)},
                                {"defaultTypingSfxId", S("")},
                                {"typingSfxVolume", Num(0.35)},
                                {"typingSfxInterval", Num(2)},
                                {"defaultTextCps", Num(38)},
                                {"activeUiPresetId", S(presetId)},
                                {"renpySdkPath", S(sdkPath)},
                                {"fonts", CreateDefaultFontSettings()},
                                {"studioUi", B(true)}})},
              {"titleScreen", CreateDefaultTitleScreen(name)},
              {"characters", Json::Array()},
              {"backgrounds", Json::Array()},
              {"audio", Json::Array()},
              {"videos", Json::Array()},
              {"uiPresets", presets},
              {"variables", Json::Array()},
              {"plugins", Json::Array()},
              {"nodes", nodes},
              {"edges", edges},
              {"scripts", scripts},
              {"fonts", Json::Array()},
              {"images", Json::Array()},
              {"animations", Json::Object()},
              {"rawFiles", Json::Array()}});
}

bool NormalizeProject(Json& p) {
  bool changed = false;
  auto ensureArray = [&](const char* key) {
    if (!p[key].isArray()) {
      p.set(key, Json::Array());
      changed = true;
    }
  };
  ensureArray("videos");
  ensureArray("plugins");
  ensureArray("variables");
  ensureArray("fonts");
  ensureArray("images");
  if (!JV(p["animations"]).truthy() || !(p["animations"].isObject() || p["animations"].isArray())) {
    p.set("animations", Json::Object());
    changed = true;
  }
  ensureArray("rawFiles");

  Json* settings = p.find("settings");
  if (!settings) settings = &p.set("settings", Json::Object());
  if (!JV((*settings)["fonts"]).truthy()) {
    settings->set("fonts", CreateDefaultFontSettings());
    changed = true;
  }
  if ((*settings)["studioUi"].type() != Json::Type::Bool) {
    settings->set("studioUi", Json::Bool(true));
    changed = true;
  }
  std::string gameTitle = JV((*settings)["gameTitle"]).truthy() ? (*settings)["gameTitle"].str() : JV(p["name"]).str();

  Json migratedTitle = MigrateTitleScreen(p.find("titleScreen"), gameTitle);
  const Json* oldTitle = p.find("titleScreen");
  if (!oldTitle || migratedTitle.Dump() != oldTitle->Dump()) {
    p.set("titleScreen", migratedTitle);
    changed = true;
  }

  const Json& presetsNow = p["uiPresets"];
  bool hasInvalidPresets = !presetsNow.isArray() || presetsNow.size() == 0 ||
                           std::any_of(presetsNow.items().begin(), presetsNow.items().end(), [](const Json& u) { return !JV(u["slots"]).truthy(); });
  if (hasInvalidPresets) {
    Json presets = Json::Array();
    presets.push(CreateDefaultGuiPreset());
    presets.push(CreateStarGuiPreset());
    p.set("uiPresets", presets);
    settings = p.find("settings");
    settings->set("activeUiPresetId", Json::String("preset_renpy_default"));
    changed = true;
  }
  for (Json& preset : p.find("uiPresets")->items()) {
    if (!JV(preset["layout"]).truthy()) {
      preset.set("layout", CreateDefaultUiLayout());
      changed = true;
    }
    if (!preset["layers"].isArray()) {
      preset.set("layers", Json::Array());
      changed = true;
    }
    if (!preset["quickButtons"].isArray()) {
      JV old = JV(preset["layout"])["quickMenu"];
      preset.set("quickButtons", CreateDefaultQuickButtons(Nullish(old["x"], 0.5), Nullish(old["y"], 0.995)));
      changed = true;
    }
    if (!JV(preset["quickStyle"]).truthy()) {
      preset.set("quickStyle", CreateDefaultQuickStyle());
      changed = true;
    }
    if (!JV(preset["title"]).truthy()) {
      preset.set("title", p["titleScreen"]);  // every preset starts from the project's title screen
      changed = true;
    } else {
      Json migrated = MigrateTitleScreen(preset.find("title"), gameTitle);
      if (migrated.Dump() != preset["title"].Dump()) {
        preset.set("title", migrated);
        changed = true;
      }
    }
    if (!JV(preset["gameMenus"]).truthy()) {
      preset.set("gameMenus", CreateDefaultGameMenus());
      changed = true;
    }
    Json* menus = preset.find("gameMenus");
    for (const char* id : kGameMenuIds) {
      if (!JV((*menus)[id]).truthy()) {
        menus->set(id, CreateDefaultGameMenu(id));
        changed = true;
      }
      Json& gm = *menus->find(id);
      const Json& buttons = gm["buttons"];
      if (std::any_of(buttons.items().begin(), buttons.items().end(), [](const Json& b) { return !b["w"].isNumber(); })) {
        Json filled = Json::Array();
        for (const Json& b : buttons.items()) filled.push(FillButton(b));
        gm.set("buttons", filled);
        changed = true;
      }
      if (std::string(id) == "history" && !JV(gm["panel"]).truthy()) {
        gm.set("historyMode", Json::String(Or(JV(gm["historyMode"]), "menu")));
        gm.set("panel", Box(0.12, 0.08, 0.76, 0.8));
        gm.set("panelColor", Json::String(Or(JV(gm["panelColor"]), "#000000b3")));
        gm.set("panelImage", Json::String(Or(JV(gm["panelImage"]), "")));
        changed = true;
      }
      if ((std::string(id) == "save" || std::string(id) == "load") && !JV(gm["slots"]).truthy()) {
        gm.set("slots", CreateDefaultFileSlots());
        changed = true;
      }
    }
    if (!JV(preset["pluginLayers"]).truthy()) {
      preset.set("pluginLayers", Json::Object());
      changed = true;
    }
    if (!JV(preset["guides"]).truthy()) {
      preset.set("guides", Json::Object());
      changed = true;
    }
  }

  if (!p["scripts"].isArray() || p["scripts"].size() == 0) {
    Json scripts = Json::Array();
    scripts.push(CreateDefaultScriptFile());
    p.set("scripts", scripts);
    changed = true;
  }
  std::vector<std::string> scriptIds;
  for (const Json& s : p["scripts"].items()) scriptIds.push_back(JV(s["id"]).str());
  std::string fallbackScript = scriptIds[0];
  Json* nodes = p.find("nodes");
  if (nodes)
    for (Json& n : nodes->items()) {
      JV sid(n["scriptId"]);
      if (!sid.truthy() || std::find(scriptIds.begin(), scriptIds.end(), sid.str()) == scriptIds.end()) {
        n.set("scriptId", Json::String(fallbackScript));
        changed = true;
      }
    }
  const Json scriptsCopy = p["scripts"];
  for (size_t i = 1; i < scriptsCopy.size(); ++i) {
    JV s(scriptsCopy[i]);
    bool has = false;
    if (nodes)
      for (const Json& n : nodes->items())
        if (JV(n["type"]).is("scriptStart") && JV(n["scriptId"]).strictEq(s["id"])) has = true;
    if (!has) {
      nodes = p.find("nodes");
      nodes->push(CreateScriptStartNode(s["id"].str(), s["title"].truthy() ? s["title"].str() : s["fileName"].str()));
      changed = true;
    }
  }
  return changed;
}
