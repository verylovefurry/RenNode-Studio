#include "FontOverrides.h"

#include <functional>

#include "App.h"

namespace {
const char* const kMenuIds[] = {"history", "save", "load", "preferences"};
const char* const kRoles[] = {"global", "dialogue", "name", "ui", "title"};

// Visits a font slot: `owner[key]` (missing or "" = no individual font).
using Slot = std::function<void(Json& owner, const char* key)>;

void EachArray(Json* arr, const std::function<void(Json&)>& fn) {
  if (arr && arr->isArray())
    for (Json& x : arr->items()) fn(x);
}

// Every per-element font slot of a preset that falls back to the UI role.
void PresetUiSlots(Json& preset, const Slot& slot) {
  auto btn = [&](Json& b) { slot(b, "font"); };
  auto layer = [&](Json& l) {
    std::string k = l["kind"].str();
    if (k == "text" || k == "button") slot(l, "font");
  };
  if (Json* gms = preset.find("gameMenus"))
    for (const char* id : kMenuIds)
      if (Json* gm = gms->find(id); gm && gm->isObject()) {
        slot(*gm, "titleFont");
        EachArray(gm->find("buttons"), btn);
        EachArray(gm->find("layers"), layer);
      }
  if (Json* pl = preset.find("pluginLayers"); pl && pl->isObject())
    for (auto& m : pl->members()) EachArray(&m.second, layer);
  if (Json* t = preset.find("title"); t && t->isObject()) {
    EachArray(t->find("buttons"), btn);
    EachArray(t->find("layers"), layer);
  }
  EachArray(preset.find("quickButtons"), btn);
  EachArray(preset.find("layers"), layer);
}

void PresetTitleSlots(Json& preset, const Slot& slot) {
  if (Json* t = preset.find("title"); t && t->isObject()) {
    slot(*t, "titleFont");
    slot(*t, "subtitleFont");
  }
}

void EachPreset(Json& project, const std::function<void(Json&)>& fn) { EachArray(project.find("uiPresets"), fn); }

bool Set(const Json& owner, const char* key) { return !owner[key].str().empty(); }

int CountPresets(const Json& project, bool ui) {
  Json copy = project;  // the visitors take mutable owners
  int n = 0;
  Slot count = [&](Json& o, const char* k) { n += Set(o, k) ? 1 : 0; };
  EachPreset(copy, [&](Json& p) { ui ? PresetUiSlots(p, count) : PresetTitleSlots(p, count); });
  return n;
}

Slot Clear() {
  return [](Json& o, const char* k) { o.erase(k); };
}

bool IsDialogueWithFont(const Json& n) { return n["type"].str() == "dialogue" && !n["data"]["font"].str().empty(); }
}  // namespace

std::vector<FontOverrideGroup> FontOverrides(const Json& project, const std::string& role) {
  const Json& f = project["settings"]["fonts"];
  std::vector<FontOverrideGroup> groups;
  auto add = [&](const char* label, int count) {
    if (count > 0) groups.push_back({tx(label), count});
  };
  int ui = CountPresets(project, true), title = CountPresets(project, false);
  int charDialogue = 0, charName = 0, nodes = 0;
  for (const Json& c : project["characters"].items()) {
    charDialogue += Set(c, "dialogueFont") ? 1 : 0;
    charName += Set(c, "nameFont") ? 1 : 0;
  }
  for (const Json& n : project["nodes"].items()) nodes += IsDialogueWithFont(n) ? 1 : 0;
  if (role == "global") {
    int roles = 0;
    for (const char* k : {"dialogue", "name", "ui", "title"}) roles += Set(f, k) ? 1 : 0;
    add("역할별 폰트(대사·이름표·UI·타이틀)", roles);
    add("GUI 버튼 · 텍스트 · 메뉴 제목", ui);
    add("타이틀 제목 · 부제목", title);
    add("캐릭터별 폰트", charDialogue + charName);
    add("텍스트 노드", nodes);
  } else if (role == "dialogue") {
    add("캐릭터별 대사 폰트", charDialogue);
    add("텍스트 노드", nodes);
  } else if (role == "name") {
    add("캐릭터별 이름표 폰트", charName);
  } else if (role == "ui") {
    add("GUI 버튼 · 텍스트 · 메뉴 제목", ui);
    add("타이틀 폰트 설정", Set(f, "title") ? 1 : 0);
  } else {
    add("타이틀 제목 · 부제목", title);
  }
  return groups;
}

void ClearFontOverrides(Json& project, const std::string& role) {
  Json* st = project.find("settings");
  Json* f = st ? st->find("fonts") : nullptr;
  auto chars = [&](const char* key) { EachArray(project.find("characters"), [&](Json& c) { c.set(key, Json::String("")); }); };
  auto nodes = [&] {
    EachArray(project.find("nodes"), [](Json& n) {
      if (IsDialogueWithFont(n))
        if (Json* d = n.find("data")) d->erase("font");
    });
  };
  if (role == "global") {
    if (f)
      for (const char* k : {"dialogue", "name", "ui", "title"}) f->set(k, Json::String(""));
    EachPreset(project, [](Json& p) {
      PresetUiSlots(p, Clear());
      PresetTitleSlots(p, Clear());
    });
    chars("dialogueFont");
    chars("nameFont");
    nodes();
  } else if (role == "dialogue") {
    chars("dialogueFont");
    nodes();
  } else if (role == "name") {
    chars("nameFont");
  } else if (role == "ui") {
    if (f) f->set("title", Json::String(""));
    EachPreset(project, [](Json& p) { PresetUiSlots(p, Clear()); });
  } else {
    EachPreset(project, [](Json& p) { PresetTitleSlots(p, Clear()); });
  }
}

void SetFontRole(Json& project, const std::string& role, const std::string& ref, bool clearOverrides) {
  if (clearOverrides) ClearFontOverrides(project, role);
  Json* st = project.find("settings");
  if (!st) st = &project.set("settings", Json::Object());
  Json* f = st->find("fonts");
  if (!f || !f->isObject()) f = &st->set("fonts", Json::Object());
  f->set(role, Json::String(ref));
}

int FontUsageCount(const Json& project, const std::string& fontId) {
  int n = 0;
  const Json& f = project["settings"]["fonts"];
  for (const char* k : kRoles) n += f[k].str() == fontId ? 1 : 0;
  for (const Json& c : project["characters"].items()) n += (c["dialogueFont"].str() == fontId || c["nameFont"].str() == fontId) ? 1 : 0;
  for (const Json& nd : project["nodes"].items()) n += (nd["type"].str() == "dialogue" && nd["data"]["font"].str() == fontId) ? 1 : 0;
  Json copy = project;
  Slot hit = [&](Json& o, const char* k) { n += o[k].str() == fontId ? 1 : 0; };
  EachPreset(copy, [&](Json& p) {
    PresetUiSlots(p, hit);
    PresetTitleSlots(p, hit);
  });
  return n;
}

void DeleteProjectFont(Json& project, const std::string& fontId) {
  if (Json* fonts = project.find("fonts"); fonts && fonts->isArray()) {
    auto& v = fonts->items();
    std::erase_if(v, [&](const Json& x) { return x["id"].str() == fontId; });
  }
  // Clear every reference so the compiler never points at a removed font file.
  if (Json* st = project.find("settings"))
    if (Json* f = st->find("fonts"))
      for (const char* k : kRoles)
        if ((*f)[k].str() == fontId) f->set(k, Json::String(""));
  EachArray(project.find("characters"), [&](Json& c) {
    for (const char* k : {"dialogueFont", "nameFont"})
      if (c[k].str() == fontId) c.set(k, Json::String(""));
  });
  EachArray(project.find("nodes"), [&](Json& n) {
    if (n["type"].str() == "dialogue" && n["data"]["font"].str() == fontId)
      if (Json* d = n.find("data")) d->erase("font");
  });
  Slot drop = [&](Json& o, const char* k) {
    if (o[k].str() == fontId) o.erase(k);
  };
  EachPreset(project, [&](Json& p) {
    PresetUiSlots(p, drop);
    PresetTitleSlots(p, drop);
  });
}
