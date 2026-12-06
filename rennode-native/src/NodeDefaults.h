#pragma once
#include <string>
#include <vector>

#include "Json.h"

// Data of a freshly added node, like createDefaultNodeData() in rennode-studio/src/store/useProjectStore.ts.
Json CreateDefaultNodeData(const std::string& type, const Json& project);

// Variable names the project knows: declared variables plus the ones event / if / input nodes use.
std::vector<std::string> ProjectVariableNames(const Json& project);

// Palette of addable node types, grouped as in the Electron node editor's side panel.
struct PaletteItem {
  const char* type;
  const char* label;  // Korean source text (tx key)
  const char* desc;
  const char* tone;   // accent / apricot / sky / rose / neutral
};
struct PaletteGroup {
  const char* title;
  std::vector<PaletteItem> items;
};
const std::vector<PaletteGroup>& NodePalette();
