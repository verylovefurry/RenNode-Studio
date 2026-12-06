#pragma once
#include <optional>
#include <string>
#include <vector>

#include "Json.h"

// Element model of the GUI preset editor (port of components/gui/guiModel.ts): which screens exist,
// which elements each screen has, and how moving or hiding an element maps back onto the preset.
// Screens: "title", "say", a game menu id, or "plugin:<screen>". Presets are edited in place.

extern const char* const kGameMenuIds[4];  // history, save, load, preferences
bool IsGameMenu(const std::string& screen);
std::wstring GameMenuLabel(const std::string& id);

struct PluginScreen {
  std::string pluginId, pluginName, screen, label;
};
// Screens defined by enabled plugins (`screen name` at the start of a line).
std::vector<PluginScreen> PluginScreens(const Json& project);

struct ScreenTab {
  std::string id;
  std::wstring label;
  bool plugin = false;
};
std::vector<ScreenTab> ScreenTabs(const Json& project);

enum class ElementKind { Image, Text, Button, Area, Plugin };
std::wstring KindLabel(ElementKind k);
ElementKind KindOf(const std::string& assetKind);  // GuiImageLayer.kind ("" = image)

struct GuiBox {
  double x = 0, y = 0;
  std::optional<double> w, h;
};
GuiBox BoxOf(const Json& box);
Json BoxJson(const GuiBox& box);

struct GuiElement {
  std::string id;
  std::wstring label;
  ElementKind kind = ElementKind::Image;
  GuiBox box;
  int visible = -1;  // -1: always shown (cannot be toggled)
  bool custom = false;  // an asset the user added (can be deleted)
};

// Parts of one save slot: positions are fractions of the slot, not of the screen.
inline bool IsSlotPart(const std::string& id) { return id.rfind("slot:", 0) == 0; }

const Json& GuidesOf(const Json& preset, const std::string& screen);
Json& GuidesFor(Json& preset, const std::string& screen);  // created when missing
const Json& LayersOf(const Json& preset, const std::string& screen);
Json* LayersFor(Json& preset, const std::string& screen);  // created when missing; nullptr for unknown screens
const Json& ButtonsOf(const Json& preset, const std::string& screen);
Json* ButtonsFor(Json& preset, const std::string& screen);  // nullptr for plugin screens

std::vector<GuiElement> ElementsOf(const Json& preset, const std::string& screen);
void ApplyBox(Json& preset, const std::string& screen, const std::string& id, const GuiBox& box);
void ApplyVisible(Json& preset, const std::string& screen, const std::string& id, bool visible);
inline bool CanToggle(const GuiElement& el) { return el.visible >= 0; }
