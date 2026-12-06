#pragma once
#include <string>
#include <vector>

#include "Json.h"

// Parses RenNode Studio header directives (`# @rennode-*`) from local plugin scripts,
// exposes declared custom nodes & GUI screens/layers, formats emitted Ren'Py code,
// and syncs declared GUI layers into the project's UI presets.

struct PluginNodeFieldSpec {
  std::string key;
  std::string label;
  std::string type = "text";  // "text" | "number" | "bool" | "select" | "code"
  std::string defaultValue;
  std::vector<std::string> options;  // for type == "select"
};

struct PluginNodeSpec {
  std::string pluginId;
  std::string pluginName;
  std::string id;         // node id unique within plugin
  std::string label;      // display name in Node Palette & card title
  std::string desc;       // subtitle in Node Palette
  std::string category;   // palette group title (default: "플러그인 노드")
  std::string tone = "accent";  // accent | apricot | sky | rose | neutral
  std::vector<PluginNodeFieldSpec> fields;
  std::vector<std::string> emitLines;
};

struct PluginGuiScreenSpec {
  std::string pluginId;
  std::string pluginName;
  std::string name;   // Ren'Py screen identifier
  std::string label;  // friendly label for GUI Preset tab (optional)
};

struct PluginGuiLayerSpec {
  std::string pluginId;
  std::string pluginName;
  std::string screen = "say";  // title | say | history | save | load | preferences | plugin:<name>
  std::string name;
  std::string kind = "plugin";  // plugin | text | button | image
  std::string pluginScreen;     // screen identifier for kind == "plugin"
  double x = 0.05;
  double y = 0.05;
  double w = 0.24;
  double h = 0.12;
  bool visible = true;
  std::string text;
  std::string color = "#ffffff";
  std::string hoverColor = "#ffffff";
  double textSize = 22.0;
  std::string action = "show_screen";
  std::string actionArg;
};

struct PluginManifest {
  std::string pluginName;    // from `# @rennode-plugin`
  std::string pluginDesc;
  std::string pluginAuthor;
  std::vector<PluginNodeSpec> nodes;
  std::vector<PluginGuiScreenSpec> guiScreens;
  std::vector<PluginGuiLayerSpec> guiLayers;
};

// Parses `# @rennode-*` directives from a plugin's code string.
PluginManifest ParsePluginManifest(const std::string& code, const std::string& pluginId = "", const std::string& pluginName = "");

// Collects all nodes declared by enabled plugins in the project.
std::vector<PluginNodeSpec> CollectPluginNodes(const Json& project);

// Finds a specific plugin node spec by (pluginId, nodeId) in enabled plugins (or any plugin if enabledOnly == false).
bool FindPluginNodeSpec(const Json& project, const std::string& pluginId, const std::string& nodeId,
                        PluginNodeSpec& out, bool enabledOnly = false);

// Expands a plugin node's `# @rennode-emit` template lines using the node's `data` JSON object.
std::vector<std::string> FormatPluginNodeEmitLines(const PluginNodeSpec& spec, const Json& nodeData);

// Palette type token helpers: "plugin:<pluginId>:<nodeId>"
std::string MakePluginPaletteType(const std::string& pluginId, const std::string& nodeId);
bool ParsePluginPaletteType(const std::string& paletteType, std::string& pluginIdOut, std::string& nodeIdOut);

// Creates default `data` JSON for a plugin node instance.
Json CreateDefaultPluginNodeData(const PluginNodeSpec& spec);

// Syncs all `# @rennode-gui-layer` directives from a plugin into the project's uiPresets (idempotent).
// Returns the number of newly created layers across presets.
int SyncPluginGuiLayers(Json& project, const Json& plugin);

// Syncs GUI layers for all enabled plugins in the project (idempotent).
int SyncAllPluginGuiLayers(Json& project);

// Removes all auto-created GUI layers belonging to `pluginId` from every uiPreset.
int RemovePluginGuiLayers(Json& project, const std::string& pluginId);

// Sample plugin template showing node + GUI layer header directives (ready to paste & register).
std::wstring SamplePluginTemplateText();
