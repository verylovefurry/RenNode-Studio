#pragma once
#include <map>
#include <string>
#include <vector>

#include "GameScreens.h"
#include "Gfx.h"
#include "Json.h"

// Native lightweight parser & Direct2D preview renderer for Ren'Py `screen` blocks defined
// in local plugins. Enables live rendering & button interaction inside GUI Preset Editor,
// Live Stage Preview, and Playtest without requiring an external Python/Ren'Py runtime.

struct PluginScreenButtonHit {
  RectF rect;          // in the same coordinate space as `bounds` (game pixels)
  std::string action;  // "return" | "hide" | "show" | "notify" | "jump" | ""
  std::string arg;
};

struct PluginScreenRenderResult {
  bool rendered = false;
  bool modal = false;
  std::vector<PluginScreenButtonHit> buttons;
};

// Finds `screen <screenName>(...):` inside enabled plugins, evaluates parameters + optional runtime
// overrides, lays out Ren'Py screen statements (add/Solid, frame, window, fixed, vbox, hbox, text,
// textbutton), and draws them inside `bounds` (game pixels).
PluginScreenRenderResult RenderPluginScreenPreview(
    Gfx& g, const Json& project, const AssetPathFn& asset, const std::string& screenName,
    const std::map<std::string, std::string>& runtimeArgs, bool calledMode, const RectF& bounds,
    const FontSpec& uiFont, float mouseGameX, float mouseGameY);

// Parses a Ren'Py statement line such as:
//   call screen my_popup(message="Hello", called=True)
//   show screen my_hud(score=10)
// Returns true if matched and fills `isCall`, `screenName`, and `args` (unquoted values).
bool ParseRenpyScreenCallLine(const std::string& line, bool& isCall, std::string& screenName,
                              std::map<std::string, std::string>& args);
